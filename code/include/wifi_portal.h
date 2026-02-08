#ifndef WIFI_PORTAL_H
#define WIFI_PORTAL_H

#include <Arduino.h>

static const char *wifi_portal_html = R"rawliteral(
<!DOCTYPE html>
<html lang="es">
<head>
  <meta charset="utf-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1" />
  <title>WiFi Setup</title>
  <style>
    body {
      font-family: Arial, sans-serif;
      background: #101418;
      color: #e9eef2;
      margin: 0;
      padding: 24px;
    }
    .card {
      max-width: 520px;
      margin: 0 auto;
      background: #171c22;
      border: 1px solid #242a33;
      border-radius: 12px;
      padding: 20px;
      box-shadow: 0 8px 24px rgba(0,0,0,0.35);
    }
    h1 { margin: 0 0 12px 0; font-size: 22px; }
    .row { margin: 12px 0; }
    label { display: block; margin-bottom: 6px; color: #c7d2db; }
    input, select {
      width: 100%;
      padding: 10px;
      border-radius: 8px;
      border: 1px solid #2a313b;
      background: #0f1317;
      color: #e9eef2;
      box-sizing: border-box;
    }
    button {
      padding: 10px 14px;
      border: 0;
      border-radius: 8px;
      background: #ff3b3b;
      color: #fff;
      cursor: pointer;
      font-weight: bold;
    }
    button.secondary {
      background: #2a313b;
    }
    .actions { display: flex; gap: 10px; }
    .status {
      margin-top: 12px;
      padding: 10px;
      background: #0f1317;
      border: 1px solid #2a313b;
      border-radius: 8px;
      min-height: 20px;
      white-space: pre-wrap;
      font-size: 13px;
    }
    a { color: #9fb8ff; text-decoration: none; }
  </style>
</head>
<body>
  <div class="card">
    <h1>Configuración WiFi</h1>
    <div class="row">
      <div class="actions">
        <button onclick="scan()">Escanear redes</button>
        <button class="secondary" onclick="status()">Ver estado</button>
      </div>
    </div>
    <div class="row">
      <label>Red encontrada</label>
      <select id="networks" onchange="pick()"></select>
    </div>
    <div class="row">
      <label>SSID</label>
      <input id="ssid" placeholder="Nombre de la red" />
    </div>
    <div class="row">
      <label>Contraseña</label>
      <input id="pass" type="password" placeholder="(vacío si no tiene)" />
    </div>
    <div class="row">
      <button onclick="save()">Guardar y conectar</button>
    </div>
    <div class="status" id="status"></div>
    <div class="row">
      <a href="/">Volver</a>
    </div>
  </div>

  <script>
    function setStatus(msg) {
      document.getElementById('status').textContent = msg;
    }

    async function scan() {
      setStatus('Escaneando...');
      const res = await fetch('/wifi/scan');
      const data = await res.json();
      const sel = document.getElementById('networks');
      sel.innerHTML = '';
      data.networks.forEach(n => {
        const opt = document.createElement('option');
        opt.value = n.ssid;
        opt.textContent = `${n.ssid} (${n.rssi} dBm${n.secure ? ', segura' : ''})`;
        sel.appendChild(opt);
      });
      if (data.networks.length) {
        document.getElementById('ssid').value = data.networks[0].ssid;
      }
      setStatus('Listo.');
    }

    function pick() {
      const sel = document.getElementById('networks');
      document.getElementById('ssid').value = sel.value;
    }

    async function save() {
      const ssid = document.getElementById('ssid').value;
      const pass = document.getElementById('pass').value;
      setStatus('Guardando y conectando...');
      const res = await fetch(`/wifi/save?ssid=${encodeURIComponent(ssid)}&pass=${encodeURIComponent(pass)}`);
      const data = await res.json();
      setStatus(JSON.stringify(data, null, 2));
    }

    async function status() {
      const res = await fetch('/wifi/status');
      const data = await res.json();
      setStatus(JSON.stringify(data, null, 2));
    }
  </script>
</body>
</html>
)rawliteral";

#endif
