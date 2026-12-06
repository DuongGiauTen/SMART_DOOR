#ifndef NETWORK_SETUP_PAGE_H
#define NETWORK_SETUP_PAGE_H

#include <Arduino.h>

static const char NETWORK_SETUP_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="vi">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Cấu hình Wi-Fi YOLO UNO</title>
<style>
*{box-sizing:border-box}body{font:16px system-ui,sans-serif;margin:0;padding:20px;background:#f3f6f8;color:#173146}
main{max-width:520px;margin:auto;padding:24px;background:white;border-radius:12px}h1{font-size:24px;margin-top:0}
label{display:block;margin:18px 0 6px}input{font:inherit;width:100%;padding:10px;border:1px solid #94a7b4;border-radius:6px}
input[type=checkbox]{width:auto}button{font:inherit;padding:12px 18px;margin-top:20px;background:#075f78;color:white;border:0;border-radius:6px}
p{line-height:1.6}small{color:#526472}#message{white-space:pre-wrap}
</style>
</head>
<body><main>
<h1>Cấu hình Wi-Fi</h1>
<p id="status" role="status">Đang đọc trạng thái thiết bị…</p>
<form id="wifiForm">
<label for="ssid">Tên mạng Wi-Fi (SSID)</label>
<input id="ssid" name="ssid" maxlength="32" required autocomplete="off">
<label for="password">Mật khẩu Wi-Fi</label>
<input id="password" name="password" type="password" maxlength="64" autocomplete="new-password">
<small>Để trống để giữ mật khẩu khi SSID không đổi.</small>
<label><input name="open_wifi" type="checkbox"> Đây là mạng không có mật khẩu</label>
<label for="door_pin">Mật khẩu cửa hiện tại</label>
<input id="door_pin" name="door_pin" type="password" inputmode="numeric" pattern="[0-9]{6}" minlength="6" maxlength="6" required autocomplete="off">
<button type="submit" id="save">Lưu cấu hình</button>
<p id="message" role="status" aria-live="polite"></p>
</form>
<p><small>Nếu Wi-Fi mới kết nối thành công, mạng cấu hình sẽ tắt. Nếu chưa kết nối được, mạng cấu hình vẫn mở để bạn sửa lại.</small></p>
</main>
<script>
(function(){
var form=document.getElementById('wifiForm'), message=document.getElementById('message');
fetch('/status',{cache:'no-store'}).then(function(r){return r.json();}).then(function(data){
document.getElementById('ssid').value=data.ssid||'';
document.getElementById('status').textContent=data.connected?'Đã kết nối Wi-Fi. IP: '+data.ip:'Chưa kết nối Wi-Fi.';
}).catch(function(){document.getElementById('status').textContent='Hãy tải lại trang nếu chưa đọc được trạng thái.';});
form.addEventListener('submit',function(event){
event.preventDefault();var button=document.getElementById('save');button.disabled=true;
message.textContent='Đang lưu…';
fetch('/wifi',{method:'POST',body:new URLSearchParams(new FormData(form))}).then(function(r){
return r.json().then(function(data){if(!r.ok)throw new Error(data.message);return data;});
}).then(function(data){
message.textContent=data.message;
document.getElementById('door_pin').value='';
document.getElementById('password').value='';
}).catch(function(error){message.textContent=error.message;}).finally(function(){button.disabled=false;});
});
})();
</script></body></html>)HTML";

#endif
