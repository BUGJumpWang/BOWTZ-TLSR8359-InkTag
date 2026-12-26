from pathlib import Path

SOURCE = Path(__file__).resolve().parents[1] / "inktag_telink_ble.c"
text = SOURCE.read_text(encoding="utf-8")

helper_start = text.index("static void inktag_process_pending_packet(void)")
process_start = text.index("void inktag_telink_ble_process(void)")
process_end = text.index("\n}", process_start) + 2
helper_end = text.index("\n}", helper_start) + 2

helper = text[helper_start:helper_end]
process = text[process_start:process_end]

# The always-running main-loop hook must remain free of a 247-byte local frame.
assert "uint8_t local[INKTAG_TELINK_MAX_PACKET]" not in text
assert "uint8_t local[INKTAG_TELINK_MAX_PACKET]" not in process
assert "inktag_process_pending_packet();" in process
assert "if (!m_rx_pending) return;" in process

# RX is processed in its static buffer, and the pending flag stays asserted
# through dispatch so an overlapping ATT write cannot overwrite the packet.
dispatch = helper.index("inktag_process_command(m_rx_packet, length);")
clear_pending = helper.index("m_rx_pending = 0u;", dispatch)
assert dispatch < clear_pending
assert "uint16_t length = m_rx_length;" in helper

# Replies and completion events use a shared static TX packet rather than
# allocating another 247-byte local array in nested command handlers.
assert "#define INKTAG_TELINK_MAX_REPLY 247u" in text
assert "static uint8_t m_tx_packet[INKTAG_TELINK_MAX_REPLY];" in text
assert text.count("uint8_t packet[INKTAG_TELINK_MAX_PACKET]") == 0
assert text.count("uint8_t *packet = m_tx_packet;") == 2
assert "sizeof(packet)" not in text
assert text.count("sizeof(m_tx_packet)") == 3
assert "uint8_t payload[96]" not in text
assert "uint8_t payload[48]" in text

# An overlapping ATT write is dropped instead of re-entering the shared TX
# scratch buffer from the controller callback context.
write_start = text.index("int inktag_telink_ble_write(void *packet)")
write_end = text.index("\n}", write_start) + 2
write_fn = text[write_start:write_end]
assert "if (m_rx_pending) return 0;" in write_fn
assert "inktag_reply_status(payload[0], payload[1], INKTAG_STATUS_BUSY)" not in write_fn

print("BOWTZ BLE stack/RX/TX buffer regression test: PASS")
