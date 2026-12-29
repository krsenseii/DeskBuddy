/*
 * api.h - API REST local para la app Android + anuncio mDNS.
 *
 * La app encuentra a Desk Buddy en la WiFi de casa buscando el servicio
 * "_deskbuddy._tcp" (mDNS) y le habla por HTTP. No hay nube de por medio.
 * Ver docs/API.md para la referencia completa.
 */
#pragma once

/* Arranca el servidor y mDNS (idempotente: solo la primera llamada hace algo). */
void api_start(void);
