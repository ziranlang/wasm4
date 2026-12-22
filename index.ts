import { fileLibrary } from "../files/workspace";
import "./console.c";
import { w4_play } from "./provider.c";

export function play(id: string, update: () => void, start?: () => void) {
  const files = fileLibrary(`wasm4-${id}`);
  w4_play(
    update,
    start,
    () => {
      let reader;
      try {
        reader = files.open("save", 2048);
      } catch {
        return undefined;
      }
      try {
        let text = "";
        for (const byte of reader.read(0, 2048)) {
          text += String.fromCharCode(byte);
        }
        return text;
      } finally {
        reader.close();
      }
    },
    (data: string) => {
      let writer;
      try {
        writer = files.create("save", 2048);
      } catch {
        return false;
      }
      try {
        writer.write(Array.from(data, (c) => c.charCodeAt(0)));
        writer.finish();
        return true;
      } catch (error) {
        writer.abort();
        return false;
      }
    }
  );
}
