class PreviewAudio {
  constructor(endpoint, onState = () => {}) {
    this.endpoint = endpoint;
    this.onState = onState;
    this.token = null;
    this.context = null;
    this.connection = null;
    this.nextTime = 0;
    this.sources = new Set();
  }

  get enabled() {
    return Boolean(this.context);
  }

  get running() {
    return this.context?.state === 'running';
  }

  get receiving() {
    return this.running && Boolean(this.connection);
  }

  enable() {
    const Audio = window.AudioContext || window.webkitAudioContext;
    if (!Audio) {
      this.onState('unavailable');
      return;
    }
    try {
      const context = this.context || new Audio({ latencyHint: 'interactive' });
      this.context = context;
      this.onState(this.running ? 'enabled' : 'blocked');
      context.resume().then(() => {
        if (this.context !== context) return;
        this.start();
        this.onState(this.running ? 'enabled' : 'blocked');
      }).catch(() => {
        if (this.context === context) this.onState('blocked');
      });
    } catch {
      this.onState('unavailable');
    }
  }

  setToken(token) {
    if (token === this.token) return;
    this.stopStream();
    this.token = token;
    this.start();
  }

  disable() {
    this.stopStream();
    const context = this.context;
    this.context = null;
    context?.close().catch(() => {});
    this.onState('disabled');
  }

  stopStream() {
    this.connection?.abort();
    this.connection = null;
    for (const source of this.sources) source.stop();
    this.sources.clear();
    this.nextTime = 0;
  }

  start() {
    if (!this.context || this.context.state !== 'running' || !this.token || this.connection) return;
    const connection = new AbortController();
    this.connection = connection;
    this.receive(this.token, connection.signal).finally(() => {
      if (this.connection === connection) this.connection = null;
    });
  }

  async receive(token, signal) {
    while (!signal.aborted) {
      let retryDelay = 800;
      try {
        const response = await fetch(this.endpoint, {
          headers: { Authorization: 'Bearer ' + token },
          cache: 'no-store', signal
        });
        if (response.status === 401) return;
        if (response.ok && response.body) {
          this.onState('enabled');
          await readPreviewFrames(response.body, pcm => {
            if (!signal.aborted) this.play(pcm);
          });
        } else if (!signal.aborted) {
          if (response.status === 429) {
            retryDelay = 2500;
            this.onState('busy');
          } else {
            this.onState('waiting');
          }
        }
      } catch {
        if (!signal.aborted) this.onState('waiting');
      }
      if (!signal.aborted) await new Promise(resolve => setTimeout(resolve, retryDelay));
    }
  }

  play(pcm) {
    const context = this.context;
    if (!context || context.state !== 'running' || !pcm.byteLength || pcm.byteLength % 4) return;
    if (this.nextTime - context.currentTime > 0.22) return;
    const frames = pcm.byteLength / 4;
    const data = new DataView(pcm.buffer, pcm.byteOffset, pcm.byteLength);
    const buffer = context.createBuffer(2, frames, 44100);
    const left = buffer.getChannelData(0);
    const right = buffer.getChannelData(1);
    for (let i = 0; i < frames; i++) {
      left[i] = data.getInt16(i * 4, true) / 32768;
      right[i] = data.getInt16(i * 4 + 2, true) / 32768;
    }
    const source = context.createBufferSource();
    source.buffer = buffer;
    source.connect(context.destination);
    this.sources.add(source);
    source.onended = () => {
      this.sources.delete(source);
      source.disconnect();
    };
    const next = this.nextTime > context.currentTime ? this.nextTime : context.currentTime + 0.06;
    source.start(next);
    this.nextTime = next + buffer.duration;
  }
}
