#!/usr/bin/ucode
const nl = require("nl80211");
for (let k in nl) {
    printf("%s: %s
", k, type(nl[k]));
}
