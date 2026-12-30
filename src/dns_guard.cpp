// Arduino-ESP32 3.3.0 NetworkManager::hostByName clears the lwIP cache on
// address changes. This may synchronously run a pending SNTP DNS callback
// on the HTTPS worker, which must hold the TCP/IP core lock to allocate UDP.
// Wrap only the cache operation, never a blocking hostname lookup or TLS call.
#if defined(BOARD_XIAO_EE05)
#include <lwip/tcpip.h>
#include <lwip/priv/tcpip_priv.h>

extern "C" void __real_dns_clear_cache();
extern "C" void __wrap_dns_clear_cache() {
#if LWIP_TCPIP_CORE_LOCKING
  const bool already_locked = sys_thread_tcpip(LWIP_CORE_LOCK_QUERY_HOLDER);
  if (!already_locked) LOCK_TCPIP_CORE();
  __real_dns_clear_cache();
  if (!already_locked) UNLOCK_TCPIP_CORE();
#else
  if (sys_thread_tcpip(LWIP_CORE_LOCK_QUERY_HOLDER)) {
    __real_dns_clear_cache();
  } else {
    tcpip_callback_wait([](void *) { __real_dns_clear_cache(); }, nullptr);
  }
#endif
}
#endif
