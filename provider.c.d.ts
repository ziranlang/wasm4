export function w4_play(
  update: () => void,
  start: (() => void) | undefined,
  load: () => string | undefined,
  save: (data: string) => boolean
): void;
