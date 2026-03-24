import { useCallback, useRef } from 'react';

/**
 * Returns a ref to attach to a resize handle element.
 * On mousedown, drags to resize the target element along the given axis.
 *
 * @param targetRef  - ref to the element being resized
 * @param axis       - 'x' resizes width, 'y' resizes height
 * @param reversed   - if true, dragging left/up increases size (for right/bottom panels)
 * @param min        - minimum size in px (default 100)
 * @param max        - maximum size in px (default Infinity)
 */
export function useResize(
  targetRef: React.RefObject<HTMLElement | null>,
  axis: 'x' | 'y',
  reversed = false,
  min = 100,
  max = Infinity,
) {
  const startPos = useRef(0);
  const startSize = useRef(0);

  const onMouseDown = useCallback((e: React.MouseEvent) => {
    e.preventDefault();
    const el = targetRef.current;
    if (!el) return;

    startPos.current  = axis === 'x' ? e.clientX : e.clientY;
    startSize.current = axis === 'x' ? el.offsetWidth : el.offsetHeight;

    const onMove = (ev: MouseEvent) => {
      const delta = (axis === 'x' ? ev.clientX : ev.clientY) - startPos.current;
      const newSize = Math.min(max, Math.max(min, startSize.current + (reversed ? -delta : delta)));
      if (axis === 'x') el.style.width  = `${newSize}px`;
      else               el.style.height = `${newSize}px`;
    };

    const onUp = () => {
      window.removeEventListener('mousemove', onMove);
      window.removeEventListener('mouseup', onUp);
    };

    window.addEventListener('mousemove', onMove);
    window.addEventListener('mouseup', onUp);
  }, [targetRef, axis, reversed, min, max]);

  return onMouseDown;
}
