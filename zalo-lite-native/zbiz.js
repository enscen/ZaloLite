// Zalo Lite & zBusiness Pro Suite
(function() {
    'use strict';

    // 0. SAFE POPUP / WINDOW.OPEN WRAPPER & SUPPRESSOR
    try {
        const _origOpen = window.open;
        window.open = function(url, target, features) {
            let win = null;
            try {
                if (_origOpen) {
                    win = _origOpen.call(window, url, target, features);
                }
            } catch(e) {}
            if (!win || win.closed) {
                return {
                    closed: false,
                    close: function() { this.closed = true; },
                    focus: function() {},
                    blur: function() {},
                    postMessage: function() {},
                    location: { href: url || '' }
                };
            }
            return win;
        };

        // Suppress false popup permission error toasts
        const suppressPopupErr = () => {
            const nodes = document.querySelectorAll('div, span, p');
            for (let i = 0; i < nodes.length; i++) {
                const el = nodes[i];
                if (el.childNodes.length === 1 && el.childNodes[0].nodeType === 3) {
                    const txt = el.innerText || '';
                    if (txt.includes('quy\u1EC1n m\u1EDF popup') || txt.includes('m\u1EDF popup m\u1EDBi')) {
                        const box = el.closest('[class*="toast"], [class*="popup"], [class*="modal"], [class*="banner"], [class*="alert"]') || el;
                        box.style.display = 'none';
                        box.remove();
                    }
                }
            }
        };
        const obs = new MutationObserver(suppressPopupErr);
        if (document.documentElement) {
            obs.observe(document.documentElement, { childList: true, subtree: true });
        } else {
            document.addEventListener('DOMContentLoaded', () => {
                obs.observe(document.documentElement, { childList: true, subtree: true });
            });
        }
    } catch(e) {}

    const getSetting = (k, def) => {
        try {
            return localStorage.getItem(k) !== null ? localStorage.getItem(k) === 'true' : def;
        } catch(e) { return def; }
    };
    const setSetting = (k, v) => {
        try {
            localStorage.setItem(k, v ? 'true' : 'false');
        } catch(e) {}
    };

    // 1. SAFE CSS INJECTION
    function injectStyle(css) {
        function apply() {
            const target = document.head || document.documentElement || document.body;
            if (target) {
                const style = document.createElement('style');
                style.textContent = css;
                target.appendChild(style);
                return true;
            }
            return false;
        }
        if (!apply()) {
            document.addEventListener('DOMContentLoaded', apply);
        }
    }

    injectStyle(`
        .zl-tab-btn {
            padding: 9px 15px;
            cursor: pointer;
            border-bottom: 2px solid transparent;
            font-weight: 500;
            color: #64748b;
            transition: all 0.2s;
            user-select: none;
            display: flex;
            align-items: center;
            gap: 6px;
            white-space: nowrap;
        }
        .zl-tab-btn:hover { color: #0068ff; }
        .zl-tab-btn.active {
            color: #0068ff;
            border-bottom-color: #0068ff;
            font-weight: 600;
        }
        .zl-biz-btn {
            background: #0068ff;
            color: #fff;
            border: none;
            border-radius: 6px;
            padding: 7px 16px;
            cursor: pointer;
            font-weight: 500;
            transition: opacity 0.2s;
        }
        .zl-biz-btn:hover { opacity: 0.9; }
        .zl-biz-btn-secondary {
            background: #f1f5f9;
            color: #334155;
            border: 1px solid #cbd5e1;
            border-radius: 6px;
            padding: 5px 12px;
            cursor: pointer;
        }
        .zl-biz-btn-secondary:hover { background: #e2e8f0; }
        .zl-biz-input {
            width: 100%;
            padding: 8px 10px;
            border: 1px solid #cbd5e1;
            border-radius: 6px;
            font-size: 13px;
            outline: none;
            box-sizing: border-box;
        }
        .zl-biz-input:focus { border-color: #0068ff; }
        .zl-qr-item {
            padding: 8px 12px;
            cursor: pointer;
            border-bottom: 1px solid #f1f5f9;
            transition: background 0.15s;
        }
        .zl-qr-item:hover, .zl-qr-item.selected {
            background: #f0f7ff;
        }
    `);

    // 2. AUDIO HOOK
    const _play = Audio.prototype.play;
    Audio.prototype.play = function() {
        try {
            const ring = localStorage.getItem('zl_ring');
            if (ring && this.src && (this.src.includes('noti') || this.src.includes('ring') || this.src.includes('sound'))) {
                this.src = ring;
            }
        } catch(e) {}
        return _play.apply(this, arguments);
    };

    // 3. MESSAGE SYNC ENGINE & TOAST
    window.__triggerZaloSync = function() {
        let triggered = false;

        // Xoa cac key chan popup/banner dong bo tren client
        try {
            for (let i = localStorage.length - 1; i >= 0; i--) {
                const k = localStorage.key(i);
                if (k && (k.startsWith('z_s2_s_b') || k.includes('sync_suggestion') || k.includes('sync_banner') || k.includes('auto_sync'))) {
                    localStorage.removeItem(k);
                }
            }
        } catch(e) {}

        // 1. Thu tim va click nut Dong bo co san tren DOM neu Zalo da render
        try {
            const btns = document.querySelectorAll('button, div, span, a');
            for (let i = 0; i < btns.length; i++) {
                const b = btns[i];
                const text = (b.innerText || '').trim();
                if ((text === '\u0110\u1ED3ng b\u1ED9 ngay' || text === '\u0110\u1ED3ng b\u1ED9 tin nh\u1EAFn' || text.includes('\u0110\u1ED3ng b\u1ED9 ngay')) &&
                    b.id !== 'zalo-custom-sync-btn' && b.id !== 'zl-sync-now-btn') {
                    b.click();
                    triggered = true;
                    break;
                }
            }
        } catch(e) {}

        // 2. Goi truc tiep Webpack Container cua Zalo Web
        try {
            let req;
            if (window.webpackJsonp) {
                window.webpackJsonp.push([
                    ['sync_invoke_' + Date.now()],
                    { 'sync_invoke_m': (m, e, r) => { req = r; } },
                    [['sync_invoke_m']]
                ]);
            }
            if (req) {
                const candidates = ['rBV8', 'MNdJ', 'V4WO', 'jDHv', 'qiiv', 'g0l9', 'deqM', '0Pjv'];
                for (let i = 0; i < candidates.length; i++) {
                    const c = candidates[i];
                    try {
                        const mod = req(c);
                        if (mod) {
                            const values = Object.values(mod);
                            for (let j = 0; j < values.length; j++) {
                                const prop = values[j];
                                if (typeof prop === 'function' && req('jDHv') && req('jDHv').ModuleContainer) {
                                    try {
                                        const instance = req('jDHv').ModuleContainer.resolve(prop);
                                        if (instance) {
                                            if (typeof instance.manualSync === 'function') {
                                                instance.manualSync(0);
                                                triggered = true;
                                            } else if (typeof instance.handleStartSync === 'function') {
                                                instance.handleStartSync();
                                                triggered = true;
                                            }
                                        }
                                    } catch(err) {}
                                }
                            }
                        }
                    } catch(err) {}
                }

                if (!triggered && req.c) {
                    const cacheMods = Object.values(req.c);
                    for (let i = 0; i < cacheMods.length; i++) {
                        const m = cacheMods[i];
                        if (m && m.exports && m.exports.SyncController && req('jDHv') && req('jDHv').ModuleContainer) {
                            try {
                                const inst = req('jDHv').ModuleContainer.resolve(m.exports.SyncController);
                                if (inst && typeof inst.manualSync === 'function') {
                                    inst.manualSync(0);
                                    triggered = true;
                                    break;
                                }
                            } catch(err) {}
                        }
                    }
                }
            }
        } catch(e) {}

        let t = document.getElementById('z-toast');
        if (!t) {
            t = document.createElement('div');
            t.id = 'z-toast';
            t.style.cssText = 'position:fixed;top:18px;left:50%;transform:translateX(-50%);background:#0068ff;color:#fff;padding:12px 24px;border-radius:8px;font-size:14px;font-weight:600;box-shadow:0 6px 20px rgba(0,0,0,0.35);z-index:9999999;font-family:-apple-system,BlinkMacSystemFont,Segoe UI,sans-serif;';
            document.body.appendChild(t);
        }
        t.innerText = '\uD83D\uDD04 \u0110ang y\u00EAu c\u1EA7u \u0111\u1ED3ng b\u1ED9 tin nh\u1EAFn! Vui l\u00F2ng m\u1EDF Zalo \u0111i\u1EC7n tho\u1EA1i v\u00E0 b\u1EA5m \u0110\u1ED3ng \u00FD.';
        t.style.display = 'block';
        setTimeout(() => { if (t) t.style.display = 'none'; }, 6000);
    };

    // 4. INJECT SYNC & PRIVACY SETTINGS BUTTONS INTO LEFT NAVBAR
    function injectNavButtons() {
        if (!document.body) return;
        const navTop = document.querySelector('.nav__tabs__top') || document.querySelector('.nav__tabs');
        if (!navTop) return;

        // Button 1: Dong bo tin nhan (Sync)
        if (!document.getElementById('zalo-custom-sync-btn')) {
            const syncBtn = document.createElement('div');
            syncBtn.id = 'zalo-custom-sync-btn';
            syncBtn.title = '\u0110\u1ED3ng b\u1ED9 tin nh\u1EAFn t\u1EEB \u0111i\u1EC7n tho\u1EA1i (Ctrl+S)';
            syncBtn.style.cssText = 'width:42px;height:42px;display:flex;align-items:center;justify-content:center;cursor:pointer;border-radius:8px;margin:3px auto;color:#ffffff;transition:background 0.2s;user-select:none;';
            syncBtn.innerHTML = '<svg width="22" height="22" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.3" stroke-linecap="round" stroke-linejoin="round"><path d="M21.5 2v6h-6M21.34 15.57a10 10 0 1 1-.57-8.38l5.67-5.67"/></svg>';
            syncBtn.onmouseenter = () => syncBtn.style.background = 'rgba(255,255,255,0.18)';
            syncBtn.onmouseleave = () => syncBtn.style.background = 'transparent';
            syncBtn.onclick = () => window.__triggerZaloSync();

            const children = navTop.children;
            if (children && children.length >= 2) {
                navTop.insertBefore(syncBtn, children[2]);
            } else {
                navTop.appendChild(syncBtn);
            }
        }

        // Button 2: Cai dat rieng tu (Privacy Settings & zBusiness) ngay ben duoi nut Dong bo
        if (!document.getElementById('zalo-custom-privacy-btn')) {
            const syncBtn = document.getElementById('zalo-custom-sync-btn');
            const privBtn = document.createElement('div');
            privBtn.id = 'zalo-custom-privacy-btn';
            privBtn.title = 'C\u00E0i \u0111\u1EB7t Ri\u00EAng t\u01B0 & zBusiness Pro (F4)';
            privBtn.style.cssText = 'width:42px;height:42px;display:flex;align-items:center;justify-content:center;cursor:pointer;border-radius:8px;margin:3px auto;color:#ffffff;transition:background 0.2s;user-select:none;';
            privBtn.innerHTML = '<svg width="22" height="22" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.3" stroke-linecap="round" stroke-linejoin="round"><path d="M12 22s8-4 8-10V5l-8-3-8 3v7c0 6 8 10 8 10z"/></svg>';
            privBtn.onmouseenter = () => privBtn.style.background = 'rgba(255,255,255,0.18)';
            privBtn.onmouseleave = () => privBtn.style.background = 'transparent';
            privBtn.onclick = () => window.__openZBizModal('tab-settings');

            if (syncBtn && syncBtn.nextSibling) {
                navTop.insertBefore(privBtn, syncBtn.nextSibling);
            } else if (syncBtn) {
                navTop.appendChild(privBtn);
            }
        }
    }

    // 5. PURGE PC DOWNLOAD BANNER (SAFE & NON-DESTRUCTIVE)
    function purgePcBanner() {
        if (!document.body) return;
        if (window.location.hostname && !window.location.hostname.includes('chat.zalo.me')) return;

        const all = document.querySelectorAll('div');
        for (let i = 0; i < all.length; i++) {
            const el = all[i];
            if (el.children.length >= 1 && el.children.length <= 6) {
                const text = (el.innerText || '').trim();
                if (text.length > 10 && text.length < 160 && (
                    text.startsWith('S\u1EED d\u1EE5ng Zalo PC \u0111\u1EC3 l\u01B0u tr\u1EEF') ||
                    (text.includes('l\u01B0u tr\u1EEF d\u00E0i h\u1EA1n') && text.includes('T\u1EA3i ngay'))
                )) {
                    const closeBtn = el.querySelector('[class*="close"], svg, i, button');
                    if (closeBtn) {
                        try { closeBtn.click(); } catch(e) {}
                    }
                    el.style.setProperty('display', 'none', 'important');
                    el.style.setProperty('height', '0px', 'important');
                    el.style.setProperty('min-height', '0px', 'important');
                    el.style.setProperty('visibility', 'hidden', 'important');
                }
            }
        }
    }

    // 6. CHAT INPUT INJECTION HELPER
    window.__insertToChatInput = function(text, autoSend) {
        const input = document.getElementById('richInput') || document.querySelector('[contenteditable="true"]');
        if (!input) return false;
        input.focus();
        try {
            document.execCommand('selectAll', false, null);
            document.execCommand('insertText', false, text);
        } catch(e) {
            input.innerText = text;
        }
        input.dispatchEvent(new Event('input', { bubbles: true }));
        input.dispatchEvent(new Event('change', { bubbles: true }));

        if (autoSend) {
            setTimeout(() => {
                const sendBtn = document.querySelector('.chat-input__send') || 
                                document.querySelector('[data-translate-title="STR_SEND"]') ||
                                document.querySelector('.btn-send');
                if (sendBtn) {
                    sendBtn.click();
                } else {
                    const ev = new KeyboardEvent('keydown', { key: 'Enter', code: 'Enter', keyCode: 13, which: 13, bubbles: true, cancelable: true });
                    input.dispatchEvent(ev);
                }
            }, 120);
        }
        return true;
    };

    // 7. QUICK REPLIES
    const DEFAULT_QR = [
        { cmd: 'gia', title: 'B\u00E1o gi\u00E1 s\u1EA3n ph\u1EA9m', text: 'D\u1EA1 s\u1EA3n ph\u1EA9m b\u00EAn em \u0111ang c\u00F3 gi\u00E1 \u01B0u \u0111\u00E3i h\u00F4m nay \u1EA1! B\u1EA1n c\u1EA7n t\u01B0 v\u1EA5n m\u1EABu n\u00E0o \u1EA1?' },
        { cmd: 'bank', title: 'Th\u00F4ng tin chuy\u1EC3n kho\u1EA3n', text: 'STK: 19036789999 - Techcombank\nCh\u1EE7 TK: NGUYEN VAN A\nN\u1ED9i dung: [T\u00EAn + S\u1ED1 \u0111i\u1EC7n tho\u1EA1i]' },
        { cmd: 'dc', title: '\u0110\u1ECBa ch\u1EC9 c\u1EEDa h\u00E0ng', text: 'C\u1EEDa h\u00E0ng m\u1EDF c\u1EEDa t\u1EEB 8h30 - 21h30 h\u00E0ng ng\u00E0y \u1EA1. R\u1EA5t h\u00E2n h\u1EA1nh \u0111\u01B0\u1EE3c \u0111\u00F3n ti\u1EBFp b\u1EA1n!' },
        { cmd: 'chao', title: 'L\u1EDDi ch\u00E0o kh\u00E1ch h\u00E0ng', text: 'D\u1EA1 Zalo Lite xin ch\u00E0o b\u1EA1n! Em c\u00F3 th\u1EC3 h\u1ED7 tr\u1EE3 g\u00EC cho m\u00ECnh \u1EA1?' }
    ];

    window.__getQuickReplies = function() {
        try {
            const raw = localStorage.getItem('zl_quick_replies');
            return raw ? JSON.parse(raw) : DEFAULT_QR;
        } catch(e) { return DEFAULT_QR; }
    };
    window.__saveQuickReplies = function(list) {
        try { localStorage.setItem('zl_quick_replies', JSON.stringify(list)); } catch(e) {}
    };

    let qrPopup = null;
    let qrSelectedIndex = 0;
    let currentFilteredQr = [];

    function ensureQrPopup() {
        if (qrPopup) return;
        qrPopup = document.createElement('div');
        qrPopup.id = 'zl-qr-popup';
        qrPopup.style.cssText = 'position:fixed;bottom:115px;left:340px;background:#ffffff;border-radius:10px;box-shadow:0 10px 30px rgba(0,0,0,0.2);border:1px solid #e2e8f0;width:340px;max-height:240px;overflow-y:auto;z-index:99999999;display:none;font-family:-apple-system,BlinkMacSystemFont,Segoe UI,sans-serif;font-size:13px;padding:4px 0;';
        document.body.appendChild(qrPopup);
    }

    function renderQrPopup(list) {
        ensureQrPopup();
        currentFilteredQr = list;
        qrSelectedIndex = 0;
        if (!list.length) { qrPopup.style.display = 'none'; return; }
        qrPopup.innerHTML = list.map((item, idx) => `
            <div class="zl-qr-item ${idx === 0 ? 'selected' : ''}" data-idx="${idx}">
                <div style="font-weight:600;color:#0068ff;display:flex;align-items:center;gap:4px;">
                    <span style="background:#e0edff;padding:1px 6px;border-radius:4px;font-size:11px;">/${item.cmd}</span>
                    <span>${item.title}</span>
                </div>
                <div style="font-size:12px;color:#64748b;margin-top:2px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;">
                    ${item.text.replace(/\n/g, ' ')}
                </div>
            </div>
        `).join('');

        qrPopup.querySelectorAll('.zl-qr-item').forEach(el => {
            el.onclick = () => {
                const idx = parseInt(el.getAttribute('data-idx'));
                if (currentFilteredQr[idx]) {
                    window.__insertToChatInput(currentFilteredQr[idx].text, false);
                    qrPopup.style.display = 'none';
                }
            };
        });

        const input = document.getElementById('richInput');
        if (input) {
            const rect = input.getBoundingClientRect();
            qrPopup.style.left = Math.max(16, rect.left) + 'px';
            qrPopup.style.bottom = (window.innerHeight - rect.top + 8) + 'px';
        }
        qrPopup.style.display = 'block';
    }

    function setupQrListener() {
        document.addEventListener('input', (e) => {
            const input = document.getElementById('richInput');
            if (!input || !input.contains(e.target)) return;
            const text = (input.innerText || '').trim();
            if (text.startsWith('/')) {
                const query = text.slice(1).toLowerCase();
                const all = window.__getQuickReplies();
                const filtered = all.filter(x => x.cmd.toLowerCase().includes(query) || x.title.toLowerCase().includes(query) || x.text.toLowerCase().includes(query));
                renderQrPopup(filtered);
            } else {
                if (qrPopup) qrPopup.style.display = 'none';
            }
        });

        document.addEventListener('keydown', (e) => {
            if (qrPopup && qrPopup.style.display !== 'none' && currentFilteredQr.length > 0) {
                if (e.key === 'ArrowDown') {
                    e.preventDefault();
                    qrSelectedIndex = (qrSelectedIndex + 1) % currentFilteredQr.length;
                    updateQrHighlight();
                } else if (e.key === 'ArrowUp') {
                    e.preventDefault();
                    qrSelectedIndex = (qrSelectedIndex - 1 + currentFilteredQr.length) % currentFilteredQr.length;
                    updateQrHighlight();
                } else if (e.key === 'Enter' || e.key === 'Tab') {
                    e.preventDefault();
                    if (currentFilteredQr[qrSelectedIndex]) {
                        window.__insertToChatInput(currentFilteredQr[qrSelectedIndex].text, false);
                        qrPopup.style.display = 'none';
                    }
                } else if (e.key === 'Escape') {
                    qrPopup.style.display = 'none';
                }
            }
        });
    }

    function updateQrHighlight() {
        if (!qrPopup) return;
        const items = qrPopup.querySelectorAll('.zl-qr-item');
        items.forEach((it, i) => {
            if (i === qrSelectedIndex) {
                it.classList.add('selected');
                it.scrollIntoView({ block: 'nearest' });
            } else {
                it.classList.remove('selected');
            }
        });
    }

    // 8. AUTO REPLY ENGINE
    const DEFAULT_AR = [
        { keywords: 'gi\u00E1, bao nhi\u00EAu, bn, price', reply: 'D\u1EA1 gi\u00E1 chi ti\u1EBFt t\u1EEBng ph\u00E2n lo\u1EA1i b\u00EAn em c\u00F3 \u0111\u00EDnh k\u00E8m trong m\u1EE5c tin nh\u1EAFn, b\u1EA1n \u0111\u1EE3i x\u00EDu em g\u1EEDi ngay nh\u00E9!', active: true },
        { keywords: '\u0111\u1ECBa ch\u1EC9, \u1EDF \u0111\u00E2u, shop \u1EDF \u0111\u00E2u', reply: 'D\u1EA1 \u0111\u1ECBa ch\u1EC9 c\u1EEDa h\u00E0ng t\u1EA1i: 123 \u0110\u01B0\u1EDDng ABC, Qu\u1EADn 1, TP.HCM \u1EA1!', active: true },
        { keywords: 'ch\u00E0o, alo, hi, hello, c\u00F3 \u0111\u00F3 kh\u00F4ng', reply: 'D\u1EA1 em ch\u00E0o b\u1EA1n! B\u1EA1n \u0111ang quan t\u00E2m s\u1EA3n ph\u1EA9m hay d\u1ECBch v\u1EE5 n\u00E0o b\u00EAn em h\u1ED7 tr\u1EE3 ngay \u1EA1?', active: true }
    ];

    window.__getAutoReplyRules = function() {
        try {
            const raw = localStorage.getItem('zl_autoreply_rules');
            return raw ? JSON.parse(raw) : DEFAULT_AR;
        } catch(e) { return DEFAULT_AR; }
    };
    window.__saveAutoReplyRules = function(list) {
        try { localStorage.setItem('zl_autoreply_rules', JSON.stringify(list)); } catch(e) {}
    };

    let repliedMsgCache = {};
    function runAutoReplyEngine() {
        if (!getSetting('zl_autoreply_enabled', false)) return;
        const frames = document.querySelectorAll('.message-frame');
        if (!frames.length) return;
        const lastFrame = frames[frames.length - 1];

        const isSelf = lastFrame.closest('.bubble-send') || lastFrame.closest('.me') || lastFrame.querySelector('.me');
        if (isSelf) return;

        const id = lastFrame.id || (lastFrame.innerText || '').trim().slice(0, 40);
        const now = Date.now();
        if (repliedMsgCache[id] && (now - repliedMsgCache[id] < 120000)) return;

        const text = (lastFrame.innerText || '').toLowerCase().trim();
        if (!text || text.length > 300) return;

        const rules = window.__getAutoReplyRules();
        let targetReply = null;
        for (const rule of rules) {
            if (!rule.active) continue;
            const keywords = rule.keywords.split(/[,|]/).map(k => k.trim().toLowerCase()).filter(Boolean);
            if (keywords.some(k => text.includes(k))) {
                targetReply = rule.reply;
                break;
            }
        }

        if (!targetReply) {
            const defaultReply = localStorage.getItem('zl_autoreply_default');
            if (defaultReply && defaultReply.trim() && getSetting('zl_autoreply_use_default', false)) {
                targetReply = defaultReply.trim();
            }
        }

        if (targetReply) {
            repliedMsgCache[id] = now;
            setTimeout(() => {
                if (window.__insertToChatInput) window.__insertToChatInput(targetReply, true);
            }, 1800);
        }
    }

    // 9. PRODUCT CATALOG
    const DEFAULT_CATALOG = [
        { name: 'S\u1EA3n ph\u1EA9m m\u1EABu 01', price: '199.000\u0111', desc: 'H\u00E0ng ch\u00EDnh h\u00E3ng cao c\u1EA5p, b\u1EA3o h\u00E0nh 12 th\u00E1ng.', img: '' },
        { name: 'S\u1EA3n ph\u1EA9m m\u1EABu 02', price: '299.000\u0111', desc: 'Phi\u00EAn b\u1EA3n n\u00E2ng c\u1EA5p m\u1EDBi nh\u1EA5t.', img: '' }
    ];

    window.__getCatalog = function() {
        try {
            const raw = localStorage.getItem('zl_catalog');
            return raw ? JSON.parse(raw) : DEFAULT_CATALOG;
        } catch(e) { return DEFAULT_CATALOG; }
    };
    window.__saveCatalog = function(list) {
        try { localStorage.setItem('zl_catalog', JSON.stringify(list)); } catch(e) {}
    };

    // 10. MAIN MODAL (SETTINGS & ZBUSINESS SUITE)
    window.__openZBizModal = function(defaultTab) {
        defaultTab = defaultTab || 'tab-settings';
        let m = document.getElementById('zl-business-modal');
        if (!m) {
            m = document.createElement('div');
            m.id = 'zl-business-modal';
            m.style.cssText = 'position:fixed;top:0;left:0;width:100vw;height:100vh;background:rgba(0,0,0,0.55);backdrop-filter:blur(3px);z-index:99999999;display:flex;align-items:center;justify-content:center;font-family:-apple-system,BlinkMacSystemFont,Segoe UI,sans-serif;';
            m.innerHTML = `
                <div style="background:#ffffff;color:#1e293b;width:700px;max-width:94vw;height:560px;max-height:92vh;border-radius:14px;box-shadow:0 16px 40px rgba(0,0,0,0.28);display:flex;flex-direction:column;overflow:hidden;border:1px solid #e2e8f0;">
                    <div style="padding:14px 20px;background:#f8fafc;border-bottom:1px solid #e2e8f0;display:flex;justify-content:space-between;align-items:center;">
                        <div style="display:flex;align-items:center;gap:10px;">
                            <div style="background:#0068ff;color:#fff;width:30px;height:30px;border-radius:8px;display:flex;align-items:center;justify-content:center;font-weight:bold;font-size:16px;">\uD83D\uDEE1\uFE0F</div>
                            <div>
                                <b style="font-size:15px;color:#0f172a;">C\u00E0i \u0111\u1EB7t Zalo Lite & Ti\u1EC7n \u00EDch zBusiness</b>
                                <div style="font-size:11px;color:#64748b;">B\u1EA3o m\u1EADt ri\u00EAng t\u01B0, \u0111\u1ED3ng b\u1ED9 & c\u00F4ng c\u1EE5 kinh doanh kh\u00F4ng gi\u1EDBi h\u1EA1n</div>
                            </div>
                        </div>
                        <span id="zl-modal-close" style="cursor:pointer;font-size:22px;color:#94a3b8;line-height:1;padding:4px;">&times;</span>
                    </div>

                    <div style="display:flex;background:#f1f5f9;border-bottom:1px solid #e2e8f0;padding:0 12px;font-size:13px;overflow-x:auto;">
                        <div class="zl-tab-btn active" data-tab="tab-settings">\uD83D\uDEE1\uFE0F Ti\u1EC7n \u00EDch Ri\u00EAng t\u01B0</div>
                        <div class="zl-tab-btn" data-tab="tab-qr">\uD83D\uDCAC Tin nh\u1EAFn nhanh</div>
                        <div class="zl-tab-btn" data-tab="tab-ar">\uD83E\uDD16 T\u1EF1 \u0111\u1ED9ng tr\u1EA3 l\u1EDDi</div>
                        <div class="zl-tab-btn" data-tab="tab-bulk">\uD83D\uDCE2 G\u1EEDi \u0111\u1ED3ng lo\u1EA1t</div>
                        <div class="zl-tab-btn" data-tab="tab-catalog">\uD83D\uDCE6 Danh m\u1EE5c SP</div>
                    </div>

                    <div id="zl-modal-body" style="flex:1;overflow-y:auto;padding:18px 22px;background:#ffffff;font-size:13px;"></div>
                </div>
            `;
            document.body.appendChild(m);

            m.querySelector('#zl-modal-close').onclick = () => m.style.display = 'none';
            m.onclick = (e) => { if (e.target === m) m.style.display = 'none'; };

            m.querySelectorAll('.zl-tab-btn').forEach(btn => {
                btn.onclick = () => {
                    m.querySelectorAll('.zl-tab-btn').forEach(b => b.classList.remove('active'));
                    btn.classList.add('active');
                    renderMainTab(btn.getAttribute('data-tab'));
                };
            });
        }

        m.style.display = 'flex';
        // Set active tab
        const tabBtns = m.querySelectorAll('.zl-tab-btn');
        tabBtns.forEach(b => {
            if (b.getAttribute('data-tab') === defaultTab) b.classList.add('active');
            else b.classList.remove('active');
        });
        renderMainTab(defaultTab);
    };

    function renderMainTab(tab) {
        const body = document.getElementById('zl-modal-body');
        if (!body) return;
        if (tab === 'tab-settings') renderPrivacyTab(body);
        else if (tab === 'tab-qr') renderTabQr(body);
        else if (tab === 'tab-ar') renderTabAr(body);
        else if (tab === 'tab-bulk') renderTabBulk(body);
        else if (tab === 'tab-catalog') renderTabCat(body);
    }

    function renderPrivacyTab(body) {
        body.innerHTML = `
            <div style="margin-bottom:14px;padding-bottom:10px;border-bottom:1px solid #e2e8f0;display:flex;justify-content:space-between;align-items:center;">
                <div>
                    <b style="font-size:14px;">C\u00E0i \u0111\u1EB7t Ri\u00EAng t\u01B0 & T\u00EDnh n\u0103ng Zalo Lite</b>
                    <div style="font-size:12px;color:#64748b;">B\u1EADt ho\u1EB7c t\u1EAFt c\u00E1c ch\u1EBF \u0111\u1ED9 \u1EA9n danh theo nhu c\u1EA7u c\u1EE7a b\u1EA1n.</div>
                </div>
                <button class="zl-biz-btn" id="zl-sync-now-btn" style="background:#0284c7;display:flex;align-items:center;gap:6px;">
                    \uD83D\uDD04 \u0110\u1ED3ng b\u1ED9 tin nh\u1EAFn ngay
                </button>
            </div>

            <div style="display:flex;flex-direction:column;gap:14px;font-size:13px;max-width:540px;">
                <label style="display:flex;justify-content:space-between;align-items:center;cursor:pointer;padding:8px 12px;background:#f8fafc;border-radius:8px;border:1px solid #e2e8f0;">
                    <div>
                        <b>\uD83D\uDC41\uFE0F \u1EA8n tr\u1EA1ng th\u00E1i "\u0110\u00E3 xem" (Anti-Seen)</b>
                        <div style="font-size:12px;color:#64748b;margin-top:2px;">\u0110\u1ED1i ph\u01B0\u01A1ng kh\u00F4ng bao gi\u1EDD th\u1EA5y ch\u1EEF "\u0110\u00E3 xem" d\u00F9 b\u1EA1n \u0111\u00E3 \u0111\u1ECDc tin nh\u1EAFn.</div>
                    </div>
                    <input type="checkbox" id="zl-opt-as" ${getSetting('zl_antiseen', true) ? 'checked' : ''} style="width:20px;height:20px;cursor:pointer;">
                </label>

                <label style="display:flex;justify-content:space-between;align-items:center;cursor:pointer;padding:8px 12px;background:#f8fafc;border-radius:8px;border:1px solid #e2e8f0;">
                    <div>
                        <b>\u270D\uFE0F \u1EA8n tr\u1EA1ng th\u00E1i "\u0110ang so\u1EA1n tin" (Anti-Typing)</b>
                        <div style="font-size:12px;color:#64748b;margin-top:2px;">Kh\u00F4ng hi\u1EC7n bi\u1EC3u t\u01B0\u1EE3ng ba ch\u1EA5m khi b\u1EA1n \u0111ang g\u00F5 ph\u00EDm.</div>
                    </div>
                    <input type="checkbox" id="zl-opt-at" ${getSetting('zl_antityping', true) ? 'checked' : ''} style="width:20px;height:20px;cursor:pointer;">
                </label>

                <label style="display:flex;justify-content:space-between;align-items:center;cursor:pointer;padding:8px 12px;background:#f8fafc;border-radius:8px;border:1px solid #e2e8f0;">
                    <div>
                        <b>\uD83D\uDD12 Xem tin nh\u1EAFn \u0111\u00E3 thu h\u1ED3i (Anti-Revoke)</b>
                        <div style="font-size:12px;color:#64748b;margin-top:2px;">Gi\u1EEF nguy\u00EAn n\u1ED9i dung g\u1ED1c k\u00E8m n\u00FAt b\u1EA5m xem tin khi ng\u01B0\u1EDDi g\u1EEDi thu h\u1ED3i.</div>
                    </div>
                    <input type="checkbox" id="zl-opt-ar" ${getSetting('zl_antirevoke', true) ? 'checked' : ''} style="width:20px;height:20px;cursor:pointer;">
                </label>

                <label style="display:flex;justify-content:space-between;align-items:center;cursor:pointer;padding:8px 12px;background:#f8fafc;border-radius:8px;border:1px solid #e2e8f0;">
                    <div>
                        <b>\u270F\uFE0F S\u1EEDa tin t\u1EA1m th\u1EDDi (Temp-Edit)</b>
                        <div style="font-size:12px;color:#64748b;margin-top:2px;">Double-click v\u00E0o tin nh\u1EAFn \u0111\u1EC3 ch\u1EC9nh s\u1EEDa offline (\u0111\u1EC3 ch\u1EE5p m\u00E0n h\u00ECnh).</div>
                    </div>
                    <input type="checkbox" id="zl-opt-te" ${getSetting('zl_tempedit', true) ? 'checked' : ''} style="width:20px;height:20px;cursor:pointer;">
                </label>

                <div style="padding:10px 12px;background:#f8fafc;border-radius:8px;border:1px solid #e2e8f0;">
                    <b style="display:block;margin-bottom:4px;">\uD83C\uDFB5 \u00C2m thanh th\u00F4ng b\u00E1o t\u00F9y ch\u1ECDn</b>
                    <input type="file" id="zl-opt-ring" accept="audio/*" style="font-size:12px;margin-top:4px;">
                </div>
            </div>

            <div style="margin-top:18px;display:flex;justify-content:flex-end;">
                <button class="zl-biz-btn" id="zl-save-settings-btn" style="padding:9px 26px;font-size:14px;">L\u01B0u c\u00E0i \u0111\u1EB7t</button>
            </div>
        `;

        body.querySelector('#zl-sync-now-btn').onclick = () => {
            window.__triggerZaloSync();
        };

        const ringIn = body.querySelector('#zl-opt-ring');
        ringIn.onchange = (e) => {
            const f = e.target.files[0];
            if (f) {
                const r = new FileReader();
                r.onload = (ev) => localStorage.setItem('zl_ring', ev.target.result);
                r.readAsDataURL(f);
            }
        };

        body.querySelector('#zl-save-settings-btn').onclick = () => {
            setSetting('zl_antiseen', body.querySelector('#zl-opt-as').checked);
            setSetting('zl_antityping', body.querySelector('#zl-opt-at').checked);
            setSetting('zl_antirevoke', body.querySelector('#zl-opt-ar').checked);
            setSetting('zl_tempedit', body.querySelector('#zl-opt-te').checked);
            alert('\u0110\u00E3 l\u01B0u c\u00E0i \u0111\u1EB7t b\u1EA3o m\u1EADt th\u00E0nh c\u00F4ng!');
        };
    }

    function renderTabQr(body) {
        const list = window.__getQuickReplies();
        body.innerHTML = `
            <div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:14px;">
                <div>
                    <b>Danh s\u00E1ch Tin nh\u1EAFn nhanh (Kh\u00F4ng gi\u1EDBi h\u1EA1n)</b>
                    <div style="font-size:12px;color:#64748b;">M\u1EB9o: G\u00F5 <b>/</b> trong \u00F4 chat \u0111\u1EC3 ch\u1ECDn nhanh m\u1EABu c\u00E2u.</div>
                </div>
                <button class="zl-biz-btn" id="zl-qr-add-btn">+ Th\u00EAm m\u1EABu m\u1EDBi</button>
            </div>
            <div id="zl-qr-list" style="display:flex;flex-direction:column;gap:8px;">
                ${list.map((it, idx) => `
                    <div style="border:1px solid #e2e8f0;border-radius:8px;padding:10px 14px;background:#f8fafc;display:flex;justify-content:space-between;align-items:center;">
                        <div style="flex:1;margin-right:12px;">
                            <div style="display:flex;align-items:center;gap:8px;">
                                <span style="background:#e0edff;color:#0068ff;font-weight:600;padding:2px 8px;border-radius:4px;font-size:11px;">/${it.cmd}</span>
                                <b>${it.title}</b>
                            </div>
                            <div style="margin-top:4px;color:#475569;white-space:pre-wrap;font-size:12px;">${it.text}</div>
                        </div>
                        <div style="display:flex;gap:6px;">
                            <button class="zl-biz-btn-secondary" onclick="window.__sendQr(${idx})">G\u1EEDi</button>
                            <button class="zl-biz-btn-secondary" style="color:#ef4444;" onclick="window.__delQr(${idx})">X\u00F3a</button>
                        </div>
                    </div>
                `).join('')}
            </div>
        `;
        body.querySelector('#zl-qr-add-btn').onclick = () => {
            const cmd = prompt('Nh\u1EADp ph\u00EDm t\u1EAFt (v\u00ED d\u1EE5: gia, dc, bank):');
            if (!cmd) return;
            const title = prompt('Ti\u00EAu \u0111\u1EC1 g\u1EE3i nh\u1EDB:');
            if (!title) return;
            const text = prompt('N\u1ED9i dung tin nh\u1EAFn:');
            if (!text) return;
            const cur = window.__getQuickReplies();
            cur.push({ cmd: cmd.trim().toLowerCase(), title: title.trim(), text: text.trim() });
            window.__saveQuickReplies(cur);
            renderTabQr(body);
        };
    }

    function renderTabAr(body) {
        const rules = window.__getAutoReplyRules();
        const enabled = getSetting('zl_autoreply_enabled', false);
        const defText = localStorage.getItem('zl_autoreply_default') || '';
        const useDef = getSetting('zl_autoreply_use_default', false);

        body.innerHTML = `
            <div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:14px;padding-bottom:12px;border-bottom:1px solid #e2e8f0;">
                <div>
                    <b>T\u00EDnh n\u0103ng Tr\u1EA3 l\u1EDDi t\u1EF1 \u0111\u1ED9ng (Auto-Reply Chatbot)</b>
                    <div style="font-size:12px;color:#64748b;">T\u1EF1 \u0111\u1ED9ng ph\u1EA3n h\u1ED3i kh\u00E1ch theo t\u1EEB kh\u00F3a ho\u1EB7c tin m\u1EB7c \u0111\u1ECBnh.</div>
                </div>
                <label style="display:flex;align-items:center;gap:8px;cursor:pointer;font-weight:600;color:#0068ff;">
                    <input type="checkbox" id="zl-ar-toggle" ${enabled ? 'checked' : ''} style="width:20px;height:20px;">
                    <span>K\u00EDch ho\u1EA1t</span>
                </label>
            </div>
            <div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:8px;">
                <b>K\u1ECBch b\u1EA3n t\u1EEB kh\u00F3a (${rules.length} quy t\u1EAFc)</b>
                <button class="zl-biz-btn" id="zl-ar-add-btn">+ Th\u00EAm k\u1ECBch b\u1EA3n</button>
            </div>
            <div id="zl-ar-list" style="display:flex;flex-direction:column;gap:8px;margin-bottom:16px;">
                ${rules.map((r, idx) => `
                    <div style="border:1px solid #e2e8f0;border-radius:8px;padding:10px 14px;background:#f8fafc;display:flex;justify-content:space-between;align-items:center;">
                        <div style="flex:1;margin-right:12px;">
                            <div style="display:flex;align-items:center;gap:6px;">
                                <span style="font-size:11px;background:#dcfce7;color:#15803d;padding:2px 6px;border-radius:4px;font-weight:600;">T\u1EEB kh\u00F3a:</span>
                                <b>${r.keywords}</b>
                            </div>
                            <div style="margin-top:4px;color:#475569;font-size:12px;">↳ ${r.reply}</div>
                        </div>
                        <div style="display:flex;align-items:center;gap:8px;">
                            <input type="checkbox" ${r.active ? 'checked' : ''} onchange="window.__toggleArRule(${idx}, this.checked)">
                            <button class="zl-biz-btn-secondary" style="color:#ef4444;" onclick="window.__delArRule(${idx})">X\u00F3a</button>
                        </div>
                    </div>
                `).join('')}
            </div>
            <div style="background:#f8fafc;border:1px solid #e2e8f0;border-radius:8px;padding:12px;">
                <label style="display:flex;align-items:center;gap:8px;cursor:pointer;font-weight:600;margin-bottom:8px;">
                    <input type="checkbox" id="zl-ar-use-def" ${useDef ? 'checked' : ''}>
                    <span>Tin nh\u1EAFn tr\u1EA3 l\u1EDDi m\u1EB7c \u0111\u1ECBnh</span>
                </label>
                <textarea id="zl-ar-def-text" class="zl-biz-input" style="height:55px;resize:none;">${defText}</textarea>
                <div style="display:flex;justify-content:flex-end;margin-top:6px;">
                    <button class="zl-biz-btn" id="zl-ar-save-def">L\u01B0u tin m\u1EB7c \u0111\u1ECBnh</button>
                </div>
            </div>
        `;

        body.querySelector('#zl-ar-toggle').onchange = (e) => setSetting('zl_autoreply_enabled', e.target.checked);
        body.querySelector('#zl-ar-use-def').onchange = (e) => setSetting('zl_autoreply_use_default', e.target.checked);
        body.querySelector('#zl-ar-save-def').onclick = () => {
            localStorage.setItem('zl_autoreply_default', body.querySelector('#zl-ar-def-text').value);
            alert('\u0110\u00E3 l\u01B0u tin nh\u1EAFn tr\u1EA3 l\u1EDDi m\u1EB7c \u0111\u1ECBnh!');
        };
        body.querySelector('#zl-ar-add-btn').onclick = () => {
            const kw = prompt('Nh\u1EADp t\u1EEB kh\u00F3a (c\u00E1ch nhau b\u1EB1ng d\u1EA5u ph\u1EA9y, v\u00ED d\u1EE5: gi\u00E1, bao nhi\u00EAu, shop \u01A1i):');
            if (!kw) return;
            const rep = prompt('N\u1ED9i dung t\u1EF1 \u0111\u1ED9ng tr\u1EA3 l\u1EDDi:');
            if (!rep) return;
            const cur = window.__getAutoReplyRules();
            cur.push({ keywords: kw.trim(), reply: rep.trim(), active: true });
            window.__saveAutoReplyRules(cur);
            renderTabAr(body);
        };
    }

    function renderTabBulk(body) {
        body.innerHTML = `
            <div style="margin-bottom:12px;">
                <b>G\u1EEDi tin nh\u1EAFn \u0111\u1ED3ng lo\u1EA1t (H\u00E0ng lo\u1EA1t)</b>
                <div style="font-size:12px;color:#64748b;">T\u1EF1 \u0111\u1ED9ng g\u1EEDi tin t\u1EDBi h\u1ED9i tho\u1EA1i g\u1EA7n \u0111\u00E2y v\u1EDBi c\u01A1 ch\u1EBF gi\u00E3n c\u00E1ch an to\u00E0n ch\u1ED1ng kh\u00F3a t\u00E0i kho\u1EA3n.</div>
            </div>
            <div style="margin-bottom:10px;">
                <label style="font-weight:600;display:block;margin-bottom:4px;">N\u1ED9i dung tin nh\u1EAFn:</label>
                <textarea id="zl-bulk-msg" class="zl-biz-input" style="height:65px;resize:none;" placeholder="Nh\u1EADp th\u00F4ng b\u00E1o, \u01B0u \u0111\u00E3i..."></textarea>
            </div>
            <div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:8px;">
                <b>Ch\u1ECDn h\u1ED9i tho\u1EA1i:</b>
                <div style="display:flex;gap:6px;">
                    <button class="zl-biz-btn-secondary" id="zl-bulk-select-all">Ch\u1ECDn t\u1EA5t c\u1EA3</button>
                    <button class="zl-biz-btn-secondary" id="zl-bulk-deselect">B\u1ECF ch\u1ECDn</button>
                    <button class="zl-biz-btn-secondary" id="zl-bulk-refresh">L\u00E0m m\u1EDBi</button>
                </div>
            </div>
            <div id="zl-bulk-convs" style="max-height:160px;overflow-y:auto;border:1px solid #e2e8f0;border-radius:8px;padding:8px;display:flex;flex-direction:column;gap:6px;background:#f8fafc;margin-bottom:12px;"></div>
            <div style="display:flex;justify-content:space-between;align-items:center;padding-top:8px;border-top:1px solid #e2e8f0;">
                <div style="font-size:12px;color:#64748b;">Gi\u00E3n c\u00E1ch an to\u00E0n: <b>2.5 - 4s</b> / tin</div>
                <button class="zl-biz-btn" id="zl-bulk-start-btn" style="background:#16a34a;padding:8px 20px;font-weight:600;">\uD83D\uDE80 B\u1EAFt \u0111\u1EA7u g\u1EEDi</button>
            </div>
            <div id="zl-bulk-progress" style="display:none;margin-top:10px;padding:10px;background:#e0edff;border-radius:8px;color:#0068ff;font-weight:600;text-align:center;"></div>
        `;

        function populateConvs() {
            const listContainer = body.querySelector('#zl-bulk-convs');
            const rawItems = document.querySelectorAll('.conv-item, [id^="conv-item_"], div[tabindex="0"][data-id], .chat-item');
            const convs = [];
            rawItems.forEach(el => {
                const titleEl = el.querySelector('.conv-item-title, .name, [class*="title"], b, span');
                const name = titleEl ? titleEl.innerText.trim() : '';
                if (name && name.length > 1 && !convs.some(x => x.name === name)) convs.push({ el, name });
            });
            if (!convs.length) {
                listContainer.innerHTML = '<div style="color:#94a3b8;text-align:center;padding:16px;">Kh\u00F4ng t\u00ECm th\u1EA5y h\u1ED9i tho\u1EA1i. H\u00E3y m\u1EDF danh s\u00E1ch chat Zalo tr\u01B0\u1EDBc.</div>';
                return;
            }
            listContainer.innerHTML = convs.map((c, i) => `
                <label style="display:flex;align-items:center;gap:10px;cursor:pointer;padding:4px 8px;border-radius:4px;background:#ffffff;border:1px solid #edf2f7;">
                    <input type="checkbox" class="zl-bulk-cb" data-idx="${i}" checked style="width:16px;height:16px;">
                    <span>${c.name}</span>
                </label>
            `).join('');
            window.__bulkConvsList = convs;
        }

        populateConvs();
        body.querySelector('#zl-bulk-refresh').onclick = populateConvs;
        body.querySelector('#zl-bulk-select-all').onclick = () => body.querySelectorAll('.zl-bulk-cb').forEach(cb => cb.checked = true);
        body.querySelector('#zl-bulk-deselect').onclick = () => body.querySelectorAll('.zl-bulk-cb').forEach(cb => cb.checked = false);

        body.querySelector('#zl-bulk-start-btn').onclick = async () => {
            const msg = body.querySelector('#zl-bulk-msg').value.trim();
            if (!msg) { alert('Vui l\u00F2ng nh\u1EADp n\u1ED9i dung tin nh\u1EAFn!'); return; }
            const selectedIdxs = [];
            body.querySelectorAll('.zl-bulk-cb').forEach(cb => { if (cb.checked) selectedIdxs.push(parseInt(cb.getAttribute('data-idx'))); });
            if (!selectedIdxs.length) { alert('Vui l\u00F2ng ch\u1ECDn \u00EDt nh\u1EA5t m\u1ED9t ng\u01B0\u1EDDi nh\u1EADn!'); return; }
            if (!confirm('B\u1EA1n c\u00F3 ch\u1EAFc mu\u1ED1n g\u1EEDi tin \u0111\u1ED3ng lo\u1EA1t t\u1EDBi ' + selectedIdxs.length + ' ng\u01B0\u1EDDi nh\u1EADn?')) return;

            const prog = body.querySelector('#zl-bulk-progress');
            prog.style.display = 'block';
            const convs = window.__bulkConvsList || [];
            for (let i = 0; i < selectedIdxs.length; i++) {
                const idx = selectedIdxs[i];
                const target = convs[idx];
                if (!target || !target.el) continue;
                prog.innerText = '\u23F3 \u0110ang g\u1EEDi (' + (i + 1) + '/' + selectedIdxs.length + '): ' + target.name + '...';
                target.el.click();
                await new Promise(r => setTimeout(r, 1200));
                if (window.__insertToChatInput) window.__insertToChatInput(msg, true);
                await new Promise(r => setTimeout(r, 2500 + Math.random() * 1000));
            }
            prog.innerText = '\u2705 \u0110\u00E3 g\u1EEDi th\u00E0nh c\u00F4ng t\u1EDBi ' + selectedIdxs.length + ' ng\u01B0\u1EDDi nh\u1EADn!';
            setTimeout(() => { prog.style.display = 'none'; }, 5000);
        };
    }

    function renderTabCat(body) {
        const catalog = window.__getCatalog();
        body.innerHTML = `
            <div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:14px;">
                <div>
                    <b>Danh m\u1EE5c s\u1EA3n ph\u1EA9m (Kh\u00F4ng gi\u1EDBi h\u1EA1n)</b>
                    <div style="font-size:12px;color:#64748b;">B\u1EA5m <b>G\u1EEDi kh\u00E1ch</b> \u0111\u1EC3 b\u00E1o gi\u00E1 ngay.</div>
                </div>
                <button class="zl-biz-btn" id="zl-cat-add-btn">+ Th\u00EAm s\u1EA3n ph\u1EA9m</button>
            </div>
            <div id="zl-cat-list" style="display:grid;grid-template-columns:1fr 1fr;gap:10px;">
                ${catalog.map((p, idx) => `
                    <div style="border:1px solid #e2e8f0;border-radius:8px;padding:10px;background:#f8fafc;display:flex;flex-direction:column;justify-content:space-between;">
                        <div>
                            <div style="display:flex;justify-content:space-between;align-items:flex-start;">
                                <b style="font-size:13px;color:#0f172a;">${p.name}</b>
                                <span style="font-weight:700;color:#0068ff;font-size:13px;">${p.price}</span>
                            </div>
                            <div style="font-size:12px;color:#64748b;margin-top:4px;">${p.desc}</div>
                        </div>
                        <div style="display:flex;justify-content:flex-end;gap:6px;margin-top:10px;padding-top:6px;border-top:1px dashed #e2e8f0;">
                            <button class="zl-biz-btn-secondary" style="color:#ef4444;" onclick="window.__delCat(${idx})">X\u00F3a</button>
                            <button class="zl-biz-btn" onclick="window.__sendCat(${idx})">G\u1EEDi kh\u00E1ch</button>
                        </div>
                    </div>
                `).join('')}
            </div>
        `;

        body.querySelector('#zl-cat-add-btn').onclick = () => {
            const name = prompt('T\u00EAn s\u1EA3n ph\u1EA9m:');
            if (!name) return;
            const price = prompt('Gi\u00E1 (v\u00ED d\u1EE5: 199.000\u0111):');
            if (!price) return;
            const desc = prompt('M\u00F4 t\u1EA3:');
            const cur = window.__getCatalog();
            cur.push({ name: name.trim(), price: price.trim(), desc: (desc || '').trim(), img: '' });
            window.__saveCatalog(cur);
            renderTabCat(body);
        };
    }

    // 11. GLOBAL BRIDGES
    window.__sendQr = (idx) => {
        const cur = window.__getQuickReplies();
        if (cur[idx]) {
            if (window.__insertToChatInput) window.__insertToChatInput(cur[idx].text, false);
            const m = document.getElementById('zl-business-modal');
            if (m) m.style.display = 'none';
        }
    };
    window.__delQr = (idx) => {
        const cur = window.__getQuickReplies();
        cur.splice(idx, 1);
        window.__saveQuickReplies(cur);
        const body = document.getElementById('zl-modal-body');
        if (body) renderTabQr(body);
    };
    window.__toggleArRule = (idx, val) => {
        const rules = window.__getAutoReplyRules();
        if (rules[idx]) { rules[idx].active = val; window.__saveAutoReplyRules(rules); }
    };
    window.__delArRule = (idx) => {
        const rules = window.__getAutoReplyRules();
        rules.splice(idx, 1);
        window.__saveAutoReplyRules(rules);
        const body = document.getElementById('zl-modal-body');
        if (body) renderTabAr(body);
    };
    window.__sendCat = (idx) => {
        const cat = window.__getCatalog();
        if (cat[idx]) {
            const p = cat[idx];
            const msg = '\uD83D\uDECD\uFE0F ' + p.name + ' - Gi\u00E1: ' + p.price + '\n\uD83D\uDCDD ' + p.desc;
            if (window.__insertToChatInput) window.__insertToChatInput(msg, false);
            const m = document.getElementById('zl-business-modal');
            if (m) m.style.display = 'none';
        }
    };
    window.__delCat = (idx) => {
        const cat = window.__getCatalog();
        cat.splice(idx, 1);
        window.__saveCatalog(cat);
        const body = document.getElementById('zl-modal-body');
        if (body) renderTabCat(body);
    };

    // 12. FLOATING BUTTON & HOTKEY
    function injectFloatingButton() {
        if (!document.body) return;
        if (!document.getElementById('zl-floating-btn')) {
            const btn = document.createElement('div');
            btn.id = 'zl-floating-btn';
            btn.title = 'C\u00E0i \u0111\u1EB7t Zalo Lite & zBusiness Pro (F4)';
            btn.style.cssText = 'position:fixed;bottom:16px;right:16px;z-index:999999;width:38px;height:38px;border-radius:50%;background:#0068ff;color:#ffffff;display:flex;align-items:center;justify-content:center;box-shadow:0 4px 14px rgba(0,104,255,0.4);cursor:pointer;user-select:none;transition:transform 0.2s;';
            btn.innerHTML = '<svg width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.3" stroke-linecap="round" stroke-linejoin="round"><path d="M12 22s8-4 8-10V5l-8-3-8 3v7c0 6 8 10 8 10z"/></svg>';
            btn.onmouseenter = () => btn.style.transform = 'scale(1.1)';
            btn.onmouseleave = () => btn.style.transform = 'scale(1.0)';
            btn.onclick = () => window.__openZBizModal('tab-settings');
            document.body.appendChild(btn);
        }
    }

    window.addEventListener('keydown', (e) => {
        if (e.key === 'F4' || (e.ctrlKey && e.shiftKey && e.key.toLowerCase() === 's') || (e.ctrlKey && e.shiftKey && e.key.toLowerCase() === 'b')) {
            e.preventDefault();
            window.__openZBizModal('tab-settings');
        }
    });

    // 13. BOOTSTRAP INITIALIZATION
    function init() {
        purgePcBanner();
        injectNavButtons();
        
        setupQrListener();

        setInterval(purgePcBanner, 400);
        setInterval(injectNavButtons, 1000);
        
        setInterval(runAutoReplyEngine, 1500);

        const obsTarget = document.body || document.documentElement;
        if (obsTarget && window.MutationObserver) {
            const obs = new MutationObserver(() => {
                purgePcBanner();
                injectNavButtons();
            });
            obs.observe(obsTarget, { childList: true, subtree: true });
        }
    }

    if (document.readyState === 'loading') {
        document.addEventListener('DOMContentLoaded', init);
    } else {
        init();
    }
})();
