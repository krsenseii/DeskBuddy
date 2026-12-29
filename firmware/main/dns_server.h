/*
 * dns_server.h - DNS mínimo para el portal cautivo: responde a CUALQUIER
 * nombre con la IP de Desk Buddy (192.168.4.1). Así el móvil detecta que
 * hay que "iniciar sesión" y abre la página de configuración automáticamente.
 */
#pragma once

void dns_server_start(void);
