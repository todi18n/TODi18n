// JavaScript side of net/webrtc_transport.cpp (Emscripten --js-library). One peer per transport: an RTCPeerConnection with two data
// channels, "rel" (ordered, reliable: the Transport's reliable messages) and "dg" (unordered, no retransmits: its datagrams).
//
// Signalling (swapping the two text blobs) is not done here; whoever drives the page does it through Module.todNet:
//   host:   code = await Module.todNet.offer(id)                 -> show it to the other player
//           await Module.todNet.accept(id, answerCode)           <- the answer the other player sends back
//   client: answerCode = await Module.todNet.answer(id, offerCode)
// A code is the session description, deflated and base64url-encoded, with all ICE candidates gathered (no trickle), so it is one paste.
// Module.todNet.onOpen(id, role) is called when a transport opens a peer (role 0 = host, 1 = client), so that a page can show its signalling UI.
// ICE servers: none by default (two browsers on one network); Module.todNetIceServers = [{urls: 'stun:...'}] adds them.
mergeInto(LibraryManager.library, {
  $TodNet__postset: 'TodNet.init();',
  $TodNet: {
    peers: [],
    init() {
      Module.todNet = Module.todNet || {};
      const N = Module.todNet;
      const enc = async (text) => {
        const bytes = new TextEncoder().encode(text);
        let out = bytes;
        if (typeof CompressionStream !== 'undefined') {
          const cs = new CompressionStream('deflate-raw');
          const w = cs.writable.getWriter(); w.write(bytes); w.close();
          out = new Uint8Array(await new Response(cs.readable).arrayBuffer());
        }
        let s = ''; for (const b of out) s += String.fromCharCode(b);
        return (typeof CompressionStream !== 'undefined' ? 'z' : 'p') + btoa(s).replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
      };
      const dec = async (code) => {
        code = code.trim();
        const kind = code[0];
        const s = atob(code.slice(1).replace(/-/g, '+').replace(/_/g, '/'));
        let bytes = new Uint8Array(s.length); for (let i = 0; i < s.length; i++) bytes[i] = s.charCodeAt(i);
        if (kind === 'z') {
          const ds = new DecompressionStream('deflate-raw');
          const w = ds.writable.getWriter(); w.write(bytes); w.close();
          bytes = new Uint8Array(await new Response(ds.readable).arrayBuffer());
        }
        return new TextDecoder().decode(bytes);
      };
      const gathered = (pc) => new Promise((resolve) => {
        if (pc.iceGatheringState === 'complete') return resolve();
        const done = () => { if (pc.iceGatheringState === 'complete') { pc.removeEventListener('icegatheringstatechange', done); resolve(); } };
        pc.addEventListener('icegatheringstatechange', done);
        setTimeout(resolve, 4000);   // a candidate that never finishes (no network) must not hang the screen
      });
      N.debug = (id) => { const p = TodNet.peers[id]; return p && { role: p.role, conn: p.pc.connectionState, ice: p.pc.iceConnectionState, gather: p.pc.iceGatheringState, rel: p.rel && p.rel.readyState, dg: p.dg && p.dg.readyState, failed: p.failed, local: p.pc.localDescription && p.pc.localDescription.sdp.split('\n').filter(l => l.startsWith('a=candidate')).length }; };
      // A closing page tells the other side at once (the channels close) instead of leaving it to the ICE time-outs.
      const closeAll = () => { for (const p of TodNet.peers) if (p && !p.closed) { p.closed = true; try { p.pc.close(); } catch (e) {} } };
      addEventListener('pagehide', closeAll);
      addEventListener('beforeunload', closeAll);
      N.state = (id) => TodNet.state(id);
      N.cancel = (id) => { const p = TodNet.peers[id]; if (p && !p.closed) { p.closed = true; try { p.pc.close(); } catch (e) {} } };
      N.offer = async (id) => {
        const p = TodNet.peers[id];
        await p.pc.setLocalDescription(await p.pc.createOffer());
        await gathered(p.pc);
        return enc(JSON.stringify(p.pc.localDescription));
      };
      N.accept = async (id, answerCode) => { await TodNet.peers[id].pc.setRemoteDescription(JSON.parse(await dec(answerCode))); };
      N.answer = async (id, offerCode) => {
        const p = TodNet.peers[id];
        await p.pc.setRemoteDescription(JSON.parse(await dec(offerCode)));
        await p.pc.setLocalDescription(await p.pc.createAnswer());
        await gathered(p.pc);
        return enc(JSON.stringify(p.pc.localDescription));
      };
    },
    state(id) {   // 0 = connecting, 1 = both channels open, 2 = failed or closed
      const p = TodNet.peers[id];
      if (!p || p.closed || p.failed || p.relClosed) return 2;
      if (p.lateFail && !p.everOpen && Date.now() >= p.patientUntil) return 2;
      const open = p.rel && p.dg && p.rel.readyState === 'open' && p.dg.readyState === 'open';
      if (open) p.everOpen = true;
      return open ? 1 : 0;
    },
    wire(p, ch) {
      ch.binaryType = 'arraybuffer';
      if (ch.label === 'rel') {
        p.rel = ch;
        ch.onmessage = (e) => { p.relQ.push(new Uint8Array(e.data)); };
        ch.onclose = () => { p.relClosed = true; };
      } else if (ch.label === 'dg') {
        p.dg = ch;
        ch.onmessage = (e) => { if (p.dgQ.length < 256) p.dgQ.push(new Uint8Array(e.data)); };
      }
    },
  },

  todnet_open__deps: ['$TodNet'],
  todnet_open: (role) => {
    const id = TodNet.peers.length;
    const p = { role, pc: new RTCPeerConnection({ iceServers: Module.todNetIceServers || [] }), rel: null, dg: null, relQ: [], dgQ: [], relClosed: false, failed: false, closed: false, everOpen: false,
      // The joining side creates its reply and then waits for a person to carry it to the host, which takes minutes; its ICE checks meanwhile
      // find nobody answering and the browser reports 'failed'. Until the channels have been open once, that is not held against it (10 minutes).
      patientUntil: role === 1 ? Date.now() + 600000 : 0 };
    TodNet.peers.push(p);
    // The other browser went away without a word (crash, cable, closed lid): the browsers notice after about 5 s ('disconnected') and give up
    // after 30 s ('failed'); a game must not freeze that long, so a link that stays disconnected for 4 s counts as broken.
    p.pc.oniceconnectionstatechange = () => {
      const st = p.pc.iceConnectionState;
      if (st === 'disconnected' && p.everOpen) { if (!p.discTimer) p.discTimer = setTimeout(() => { p.failed = true; }, 4000); }
      else if (p.discTimer) { clearTimeout(p.discTimer); p.discTimer = 0; }
    };
    p.pc.onconnectionstatechange = () => {
      const cs = p.pc.connectionState;
      if (cs === 'failed') { if (p.everOpen || Date.now() >= p.patientUntil) p.failed = true; else p.lateFail = true; }
      else if (cs === 'closed' && !p.closed) p.failed = true;
      else if (cs === 'connected') p.lateFail = false;
    };
    if (role === 0) {
      TodNet.wire(p, p.pc.createDataChannel('rel', { ordered: true }));
      TodNet.wire(p, p.pc.createDataChannel('dg', { ordered: false, maxRetransmits: 0 }));
    } else {
      p.pc.ondatachannel = (e) => TodNet.wire(p, e.channel);
    }
    if (Module.todNet.onOpen) Module.todNet.onOpen(id, role);
    return id;
  },
  todnet_state__deps: ['$TodNet'],
  todnet_state: (id) => TodNet.state(id),
  todnet_send_rel__deps: ['$TodNet'],
  todnet_send_rel: (id, ptr, n) => {
    const p = TodNet.peers[id];
    if (!p || !p.rel || p.rel.readyState !== 'open') return 0;
    p.rel.send(HEAPU8.slice(ptr, ptr + n));
    return 1;
  },
  todnet_send_dg__deps: ['$TodNet'],
  todnet_send_dg: (id, ptr, n) => {
    const p = TodNet.peers[id];
    if (!p || !p.dg || p.dg.readyState !== 'open') return 0;
    p.dg.send(HEAPU8.slice(ptr, ptr + n));
    return 1;
  },
  // size of the next reliable message / datagram, 0 = none, -1 = closed
  todnet_peek_rel__deps: ['$TodNet'],
  todnet_peek_rel: (id) => {
    const p = TodNet.peers[id];
    if (!p) return -1;
    if (p.relQ.length) return p.relQ[0].length || 1;   // an empty message is not used by the session layer
    return p.relClosed || p.closed || p.failed ? -1 : 0;
  },
  todnet_take_rel__deps: ['$TodNet'],
  todnet_take_rel: (id, ptr) => { const m = TodNet.peers[id].relQ.shift(); HEAPU8.set(m, ptr); return m.length; },
  todnet_peek_dg__deps: ['$TodNet'],
  todnet_peek_dg: (id) => {
    const p = TodNet.peers[id];
    if (!p) return -1;
    if (p.dgQ.length) return p.dgQ[0].length || 1;
    return p.relClosed || p.closed || p.failed ? -1 : 0;
  },
  todnet_take_dg__deps: ['$TodNet'],
  todnet_take_dg: (id, ptr, cap) => { const m = TodNet.peers[id].dgQ.shift(); const n = Math.min(m.length, cap); HEAPU8.set(m.subarray(0, n), ptr); return n; },
  todnet_close__deps: ['$TodNet'],
  todnet_close: (id) => {
    const p = TodNet.peers[id];
    if (!p || p.closed) return;
    p.closed = true;
    try { p.pc.close(); } catch (e) {}
  },
});
