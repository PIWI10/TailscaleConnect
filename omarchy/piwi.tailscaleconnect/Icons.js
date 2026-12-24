.pragma library

// Glyphes Material Design de la Nerd Font (JetBrainsMono Nerd Font), codes vérifiés dans glyphnames.json.
var font = "JetBrainsMono Nerd Font"
var monitor = String.fromCodePoint(0xF0379)
var monitorShare = String.fromCodePoint(0xF1483)
var check = String.fromCodePoint(0xF012C)
var close = String.fromCodePoint(0xF0156)
var copy = String.fromCodePoint(0xF018F)
var send = String.fromCodePoint(0xF048A)
var options = String.fromCodePoint(0xF08BB)
var refresh = String.fromCodePoint(0xF0450)
var cutAll = String.fromCodePoint(0xF015C)
var shieldLock = String.fromCodePoint(0xF0CCC)
var lan = String.fromCodePoint(0xF0317)
var qrcode = String.fromCodePoint(0xF0432)
var link = String.fromCodePoint(0xF0339)
var openNew = String.fromCodePoint(0xF03CC)
var eye = String.fromCodePoint(0xF06D0)

var back = String.fromCodePoint(0xF004D)
var devices = String.fromCodePoint(0xF0FB0)
var history = String.fromCodePoint(0xF02DA)
var cursor = String.fromCodePoint(0xF01C0)
var chevron = String.fromCodePoint(0xF0142)

function osIcon(os) {
  var v = String(os || "").toLowerCase()
  if (v === "linux") return String.fromCodePoint(0xF033D)
  if (v === "macos" || v === "ios") return String.fromCodePoint(0xF0035)
  if (v === "windows") return String.fromCodePoint(0xF05B3)
  if (v === "android") return String.fromCodePoint(0xF0032)
  return String.fromCodePoint(0xF048B)
}
