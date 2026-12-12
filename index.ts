import type { SoundData } from "../love/love";
import { native } from "ziran";
import {
  audio,
  sound,
  open,
  run,
  graphics,
  keyboard,
  mouse,
  window
} from "../love/love";
import "./console.c";
import { w4_mount, w4_step, w4_draw } from "./player.c";

const read = native("love.filesystem.read") as (name: string) => string | undefined;
const write = native("love.filesystem.write") as (
  name: string,
  data: string
) => boolean;

/** Connect one C cartridge to the ZX window and input providers. */
export function play(id: string, update: () => void, start?: () => void) {
  const game = open();
  const saveFile = `wasm4-${id}.sav`;
  w4_mount({
    update,
    key: keyboard.isDown,
    mouseX: mouse.getX,
    mouseY: mouse.getY,
    mouseButton: mouse.isDown,
    color: graphics.setColor,
    samples: (count: number, rate: number) => sound.newSoundData(count, rate, 16, 2),
    left: (data: SoundData, index: number, value: number) =>
      data.setSample(index, 1, value),
    right: (data: SoundData, index: number, value: number) =>
      data.setSample(index, 2, value),
    source: audio.newSource,
    play: audio.play,
    stop: audio.stop,
    background: () => graphics.rectangle("fill", 0, 0, 160, 160),
    span: (x: number, y: number, width: number) =>
      graphics.rectangle("fill", x, y, width, 1),
    load: () => read(saveFile),
    save: (bytes: string) => write(saveFile, bytes)
  });
  game.load = () => {
    window.setMode(640, 640);
    if (start) {
      start();
    }
  };
  game.update = w4_step;
  game.draw = () => {
    graphics.scale(4, 4);
    w4_draw();
  };
  run();
}
