static RAM uint8_t m_gallery_clock_started;
static RAM uint32_t m_gallery_tick,m_gallery_subsecond,m_gallery_seconds,m_gallery_upload_last;

static uint32_t inktag_gallery_now(void)
{
    const uint32_t tick=clock_time();
    if (m_gallery_clock_started) {
        const uint32_t delta=tick-m_gallery_tick;
        m_gallery_seconds+=delta/CLOCK_16M_SYS_TIMER_CLK_1S;
        m_gallery_subsecond+=delta%CLOCK_16M_SYS_TIMER_CLK_1S;
        if (m_gallery_subsecond>=CLOCK_16M_SYS_TIMER_CLK_1S) {
            m_gallery_subsecond-=CLOCK_16M_SYS_TIMER_CLK_1S;
            ++m_gallery_seconds;
        }
    }
    m_gallery_tick=tick;
    m_gallery_clock_started=1u;
    return m_gallery_seconds;
}

static inktag_status_v2_t inktag_gallery_render(void *unused,uint8_t slot)
{
    uint8_t segment;
    (void)unused;
    epd_invalidate_reference_frame();
    EPD_420_init();
    for (segment=0u;segment<2u;++segment) {
        const inktag_status_v2_t status=inktag_gallery_read_plane(slot,segment,epd_buffer,EPD_PLANE_SIZE);
        if (status!=INKTAG_STATUS_OK) {EPD_420_sleep();return status;}
        inktag_bowtz_invert_plane(epd_buffer,EPD_PLANE_SIZE);
        EPD_420_write_plane(segment==0u?0x24u:0x26u,epd_buffer,EPD_PLANE_SIZE);
    }
    EPD_420_refresh_start();
    epd_update_state=1u;
    first_draw_pending=0u;
    force_refresh_flag=0u;
    return INKTAG_STATUS_OK;
}

static void inktag_gallery_context(inktag_gallery_context_t *ctx)
{
    const uint16_t mtu=blc_att_getEffectiveMtuSize(0u);
    const battery_reading_t *power=battery_get_reading();
    const int64_t utc=(int64_t)get_time()-(int32_t)m_timezone_minutes*60;
    ctx->screen_profile=m_screen_profile;
    ctx->now_seconds=inktag_gallery_now();
    ctx->created_unix=utc>=946684800 && utc<=UINT32_MAX?(uint32_t)utc:0u;
    ctx->max_write_chunk=mtu<23u?13u:mtu>250u?240u:(uint16_t)(mtu-10u);
    ctx->flash_blocked=m_recovery_mode_active!=0u;
    ctx->write_blocked=!(power->valid&BATTERY_READING_VOLTAGE_VALID) || power->voltage_mv<2600u;
    ctx->display_blocked=epd_update_state || m_transfer.active || m_commit_pending ||
        inktag_display_completion_active(&m_display_completion);
    ctx->render_context=0;
    ctx->render=inktag_gallery_render;
}

static bool inktag_gallery_dispatch(const inktag_protocol_request_t *request)
{
    static uint8_t response[INKTAG_TELINK_MAX_REPLY-INKTAG_TELINK_HEADER_SIZE];
    inktag_gallery_context_t ctx;
    inktag_gallery_reply_t result;
    inktag_status_v2_t status;
    uint16_t capacity,mtu;
    const uint8_t op=request->opcode;
    const bool object02=op==INKTAG_CMD_TRANSFER_BEGIN && request->payload_length>0u &&
                  request->payload[0]==INKTAG_TRANSFER_OBJECT_STORED_IMAGE;
    const bool gallery_transfer=inktag_gallery_upload_active() && op>=INKTAG_CMD_TRANSFER_BEGIN &&
                          op<=INKTAG_CMD_GET_TRANSFER_STATUS;
    const bool gallery_mode=op==INKTAG_CMD_SET_DISPLAY_MODE && request->payload_length>0u &&
        (request->payload[0]==INKTAG_DISPLAY_MODE_RESOURCE || request->payload[0]==INKTAG_DISPLAY_MODE_SLIDESHOW);
    const bool gallery_stop=op==INKTAG_CMD_DISPLAY_ACTION && request->payload_length>0u &&
        request->payload[0]==INKTAG_DISPLAY_ACTION_PAUSE;
    if (!object02 && !gallery_transfer && !gallery_mode && !gallery_stop &&
        (op<INKTAG_CMD_GET_RESOURCE_INFO || op>INKTAG_CMD_CLEAR_RESOURCES)) return false;
    inktag_gallery_context(&ctx);
    mtu=blc_att_getEffectiveMtuSize(0u);
    capacity=mtu>6u?(uint16_t)(mtu-6u):0u;
    if (capacity>sizeof(response)) capacity=sizeof(response);
    status=inktag_gallery_command(&ctx,request,response,capacity,&result);
    if (status==INKTAG_STATUS_OK) {
        if (op==INKTAG_CMD_TRANSFER_BEGIN || op==INKTAG_CMD_TRANSFER_WRITE)
            m_gallery_upload_last=ctx.now_seconds;
        if (result.display_mode) {
            m_display_mode=result.display_mode;
            m_display_auto_refresh_hold=1u;
            m_native_page_select_armed=0u;
        }
        if (gallery_stop && m_display_mode==INKTAG_DISPLAY_MODE_SLIDESHOW)
            m_display_mode=INKTAG_DISPLAY_MODE_RESOURCE;
        if (result.display_started)
            inktag_arm_display_completion(op,request->transaction_id,0u);
    }
    inktag_reply(op,request->transaction_id,status,response,status==INKTAG_STATUS_OK?result.length:0u);
    return true;
}

void inktag_telink_gallery_quiesce(void)
{
    inktag_gallery_abort_upload();
    inktag_gallery_stop();
    if (m_display_mode==INKTAG_DISPLAY_MODE_SLIDESHOW) m_display_mode=INKTAG_DISPLAY_MODE_RESOURCE;
}

uint8_t inktag_telink_gallery_process(void)
{
    inktag_gallery_context_t ctx;
    if (inktag_gallery_upload_active()) {
        if (inktag_gallery_now()-m_gallery_upload_last<60u) return 1u;
        inktag_gallery_abort_upload();
    }
    if (m_display_mode!=INKTAG_DISPLAY_MODE_SLIDESHOW) return 0u;
    inktag_gallery_context(&ctx);
    if (inktag_gallery_poll(&ctx)) return 1u;
    if (!inktag_gallery_slideshow_active()) m_display_mode=INKTAG_DISPLAY_MODE_RESOURCE;
    return 0u;
}
