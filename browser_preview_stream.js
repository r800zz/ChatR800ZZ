let latest = null;
let decoding = false;
let awaitingFrame = false;

async function deliverFrame() {
  if (decoding || awaitingFrame || !latest) return;
  decoding = true;
  const jpeg = latest;
  latest = null;
  try {
    const bitmap = await createImageBitmap(new Blob([jpeg], { type: 'image/jpeg' }));
    awaitingFrame = true;
    postMessage({ bitmap }, [bitmap]);
  } catch {
    awaitingFrame = false;
  } finally {
    decoding = false;
    if (!awaitingFrame && latest) deliverFrame();
  }
}

async function readPreviewFrames(body, onFrame) {
  const reader = body.getReader();
  const header = new Uint8Array(4);
  const length = new DataView(header.buffer);
  let frame = null;
  let used = 0;
  try {
    while (true) {
      const { value, done } = await reader.read();
      if (done) return;
      for (let offset = 0; offset < value.length;) {
        const target = frame || header;
        const size = Math.min(value.length - offset, target.length - used);
        target.set(value.subarray(offset, offset + size), used);
        used += size;
        offset += size;
        if (used !== target.length) continue;
        used = 0;
        if (frame) {
          onFrame(frame);
          frame = null;
        } else {
          const bytes = length.getUint32(0);
          if (bytes > 10 * 1024 * 1024) throw new Error('Invalid preview frame length');
          if (bytes) frame = new Uint8Array(bytes);
        }
      }
    }
  } finally {
    await reader.cancel().catch(() => {});
    reader.releaseLock();
  }
}

async function receivePreview(token) {
  while (true) {
    let retryDelay = 500;
    try {
      const response = await fetch('stream', {
        headers: { Authorization: 'Bearer ' + token },
        cache: 'no-store'
      });
      if (response.status === 401) {
        postMessage({ unauthorized: true });
        return;
      }
      if (response.ok && response.body) {
        await readPreviewFrames(response.body, frame => {
          latest = frame;
          deliverFrame();
        });
        postMessage({ status: 'Waiting for the Windows browser to reconnect…' });
      } else if (response.status === 429) {
        postMessage({ status: '3 viewer connections are open. Close an unused viewer tab to continue.' });
        retryDelay = 2500;
      } else {
        postMessage({ status: response.status === 503 ? 'Start PC Browser Server or PC Window Server in ChatR800ZZ.' :
          'Windows browser unavailable (HTTP ' + response.status + ').' });
      }
    } catch {
      postMessage({ status: 'Waiting for the Windows browser to reconnect…' });
    }
    await new Promise(resolve => setTimeout(resolve, retryDelay));
  }
}

if (typeof document === 'undefined') {
  self.onmessage = ({ data }) => {
    if (data.ack) {
      awaitingFrame = false;
      deliverFrame();
    } else {
      receivePreview(data.token);
    }
  };
}
