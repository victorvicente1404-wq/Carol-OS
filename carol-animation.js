/* Carol-OS — sprite animation player
   Prepared for real frame-by-frame sprite sheets.
   The current SVG remains visible until a sprite sheet is supplied.
*/
(() => {
  "use strict";

  class CarolSpritePlayer {
    constructor(stage, options = {}) {
      this.stage = stage;
      this.canvas = stage.querySelector(".carol-sprite");
      this.fallback = stage.querySelector(".carol-fallback");
      this.ctx = this.canvas?.getContext("2d");
      this.image = new Image();
      this.frame = 0;
      this.elapsed = 0;
      this.lastTime = 0;
      this.raf = 0;
      this.state = "idle";
      this.animations = options.animations || {};
      this.ready = false;
      this.onFrame = this.draw.bind(this);
      const source = options.src || this.canvas?.dataset.sheet;
      if (!source || !this.canvas || !this.ctx) return;
      this.image.onload = () => {
        this.ready = true;
        this.canvas.hidden = false;
        if (this.fallback) this.fallback.hidden = true;
        this.play("idle");
        this.raf = requestAnimationFrame(this.onFrame);
      };
      this.image.onerror = () => {
        console.warn("[Carol] Não foi possível carregar o spritesheet; mantendo a arte provisória.");
      };
      this.image.src = source;
    }

    play(name) {
      if (!this.animations[name]) return;
      if (this.state !== name) {
        this.state = name;
        this.frame = 0;
        this.elapsed = 0;
      }
    }

    draw(time) {
      if (!this.ready) return;
      const animation = this.animations[this.state];
      if (!animation) return;
      if (!this.lastTime) this.lastTime = time;
      const delta = Math.min(time - this.lastTime, 100);
      this.lastTime = time;
      this.elapsed += delta;
      const frameDuration = 1000 / (animation.fps || 8);
      while (this.elapsed >= frameDuration) {
        this.elapsed -= frameDuration;
        this.frame += 1;
        if (this.frame >= animation.frames) {
          this.frame = animation.loop === false ? animation.frames - 1 : 0;
        }
      }
      const width = animation.frameWidth;
      const height = animation.frameHeight;
      const sx = (animation.startX || 0) + this.frame * width;
      const sy = animation.row * height;
      this.canvas.width = width;
      this.canvas.height = height;
      this.ctx.clearRect(0, 0, width, height);
      this.ctx.imageSmoothingEnabled = false;
      this.ctx.drawImage(this.image, sx, sy, width, height, 0, 0, width, height);
      this.raf = requestAnimationFrame(this.onFrame);
    }

    destroy() {
      cancelAnimationFrame(this.raf);
    }
  }

  // Enable when assets/carol-sprites.png and its frame layout are ready.
  // Example: window.carolPlayer.play("walk")
  const stage = document.querySelector("[data-carol-stage]");
  if (stage) {
    const player = new CarolSpritePlayer(stage, {
      src: stage.dataset.spriteSheet || "",
      animations: {}
    });
    window.carolPlayer = player;
  }
})();
