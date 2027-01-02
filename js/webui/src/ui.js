// Building blocks for the page

import { showCover } from './covers.js';
import { ICONS } from './icons.js';

/** Creates an element. Names and titles of music only ever get in as text, never as HTML. */
export function h(tag, properties = {}, ...children)
{
    const el = document.createElement(tag);
    for (const [name, value] of Object.entries(properties)) {
        if (value === undefined || value === null || value === false) continue;
        if (name.startsWith('on')) el.addEventListener(name.slice(2), value);
        else el.setAttribute(name, value === true ? '' : value);
    }
    el.append(...children.flat(Infinity).filter((c) => c !== undefined && c !== null && c !== false && c !== ''));
    return el;
}

export function icon(name, size = 24)
{
    const el = document.createElement('span');
    el.className = 'icon';
    el.innerHTML = `<svg viewBox="0 0 24 24" width="${size}" height="${size}" fill="currentColor" fill-rule="evenodd" aria-hidden="true">${ICONS[name]}</svg>`;
    return el;
}

export const iconButton = (name, label, onclick, size) =>
    h('button', { type: 'button', class: 'icon-button', 'aria-label': label, title: label, onclick }, icon(name, size));

export const button = (label, onclick, { icon: name, primary } = {}) =>
    h('button', { type: 'button', class: primary ? 'button primary' : 'button', onclick }, name && icon(name, 22), label);

/** A small cover, or an icon if there is none. `source` has a key and a url. With `now` it doesn't wait until it can be seen. */
export function cover(source, placeholder = 'album', options)
{
    const el = h('span', { class: 'cover' }, icon(placeholder, 24));
    if (source) showCover(el, source, options);
    return el;
}

// --- Messages ---

let toastTimer;
export function toast(message)
{
    const el = document.getElementById('toast');
    el.textContent = message;
    el.classList.add('shown');
    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => el.classList.remove('shown'), 4000);
}

/** Errors made on purpose are for the user, all others for the developer. */
export const isBug = (e) => e.constructor !== Error && e.status === undefined;

/** Runs a command and shows what went wrong, or `done` if nothing did. */
export async function attempt(action, done)
{
    try {
        const result = await action();
        if (done) toast(typeof done === 'function' ? done(result) : done);
        return result;
    } catch (e) {
        toast(e.message);
        if (isBug(e)) console.error(e);
        return undefined;
    }
}

// --- Dialogs and menus ---

function open(el, onclose)
{
    el.addEventListener('click', (e) => { if (e.target === el) el.close(); });
    el.addEventListener('close', () => { el.remove(); onclose?.(); });
    document.body.append(el);
    el.showModal();
    return el;
}

/** `items` are [name, action, isChecked, hint], or a string for a heading. `at` is the event or element it belongs to. */
export function menu(at, title, items)
{
    const hasChecks = items.some((i) => i[2] !== undefined && typeof i !== 'string');
    const el = h('dialog', { class: 'menu', 'aria-label': title });
    el.append(
        h('div', { class: 'menu-title' }, title),
        ...items.filter(Boolean).map((item) => typeof item === 'string'
            ? h('div', { class: 'menu-heading' }, item)
            : h('button', { type: 'button', onclick: () => { el.close(); item[1](); } },
                hasChecks && h('span', { class: 'check' }, item[2] && icon('check', 20)), h('span', {}, item[0], item[3] && h('span', { class: 'hint' }, item[3]))))
    );
    // Opened with the keyboard, a click has no position
    const box = at instanceof Element ? at.getBoundingClientRect() : at.currentTarget?.getBoundingClientRect?.();
    const hasPoint = !(at instanceof Element) && (at.clientX || at.clientY);
    const [x, y] = hasPoint ? [at.clientX, at.clientY] : [box?.left ?? 0, box?.bottom ?? 0];
    open(el);
    // On small screens it is at the bottom, which the style sheet does
    el.style.setProperty('--x', `${Math.max(8, Math.min(x, innerWidth - el.offsetWidth - 8))}px`);
    el.style.setProperty('--y', `${Math.max(8, Math.min(y, innerHeight - el.offsetHeight - 8))}px`);
}

export const popup = (title, content) => {
    const el = h('dialog', { class: 'dialog', 'aria-label': title });
    el.append(h('h2', {}, title), content, h('div', { class: 'dialog-buttons' }, button('Close', () => el.close())));
    return open(el);
};

/** Resolves to true only if it is confirmed. */
export const confirm = (question, yes) => new Promise((resolve) => {
    let answer = false;
    const el = h('dialog', { class: 'dialog', 'aria-label': question });
    el.append(
        h('p', {}, question),
        h('div', { class: 'dialog-buttons' },
            button('Cancel', () => el.close()),
            button(yes, () => { answer = true; el.close(); }, { primary: true }))
    );
    open(el, () => resolve(answer));
});

/** Resolves to the text, or null if there is none. */
export const ask = (title, value = '') => new Promise((resolve) => {
    let answer = null;
    const input = h('input', { type: 'text', value, 'aria-label': title, class: 'field' });
    const el = h('dialog', { class: 'dialog', 'aria-label': title });
    el.append(h('form', { onsubmit: (e) => { e.preventDefault(); answer = input.value.trim() || null; el.close(); } },
        h('h2', {}, title), input,
        h('div', { class: 'dialog-buttons' }, button('Cancel', () => el.close()), h('button', { class: 'button primary' }, 'OK'))
    ));
    open(el, () => resolve(answer));
    input.select();
});

// --- Long lists ---

const GAP = 24;

/**
 * Shows only the part of a long list that can be seen. With `card` it is a grid of squares with a text of TEXT pixels,
 * at least `card` pixels wide; otherwise a list with rows of `height` pixels.
 */
export class LongList
{
    constructor(scroller, { count, render, card, height = 60 })
    {
        Object.assign(this, { scroller, count, render, card, height, shown: new Map() });
        this.el = h('div', { class: 'long-list' });
        this.update = this.update.bind(this);
        scroller.addEventListener('scroll', this.update, { passive: true });
        this.observer = new ResizeObserver(this.update);
        this.observer.observe(this.el);
        this.observer.observe(scroller);
    }

    destroy()
    {
        this.scroller.removeEventListener('scroll', this.update);
        this.observer.disconnect();
    }

    measure()
    {
        const width = this.el.clientWidth;
        if (!this.card) return { columns: 1, width, step: width, row: this.height, item: this.height };
        const gap = width < 600 ? 14 : GAP;
        const columns = Math.max(2, Math.floor((width + gap) / (this.card(width) + gap)));
        const size = (width - gap * (columns - 1)) / columns;
        return { columns, width: size, step: size + gap, row: size + 56 + gap, item: size + 56 };
    }

    /** The top of the list inside of what scrolls. */
    get top() { return this.el.getBoundingClientRect().top - this.scroller.getBoundingClientRect().top + this.scroller.scrollTop; }

    update()
    {
        if (!this.el.isConnected || !this.el.clientWidth) return;
        const { columns, width, step, row, item } = this.measure();
        this.el.style.height = `${Math.ceil(this.count / columns) * row}px`;
        const offset = this.scroller.scrollTop - this.top;
        const first = Math.max(0, Math.floor(offset / row) - 3) * columns;
        const end = Math.min(this.count, (Math.ceil((offset + this.scroller.clientHeight) / row) + 3) * columns);
        for (const [i, el] of this.shown) if (i < first || i >= end) { el.remove(); this.shown.delete(i); }
        for (let i = first; i < end; i++) {
            let el = this.shown.get(i);
            if (!el) {
                el = this.render(i);
                this.shown.set(i, el);
                // The order matters for screen readers and the tab key
                this.el.insertBefore(el, this.shown.get(i + 1) ?? null);
            }
            el.style.cssText = `position:absolute;box-sizing:border-box;width:${width}px;height:${item}px;` +
                `left:${(i % columns) * step}px;top:${Math.floor(i / columns) * row}px`;
        }
    }

    /** Draws everything again. */
    refresh(count = this.count)
    {
        this.count = count;
        this.shown.clear();
        this.el.replaceChildren();
        this.update();
    }

    scrollTo(i, center = false, isSmooth = false)
    {
        const { columns, row } = this.measure();
        const top = this.top + Math.floor(i / columns) * row - (center ? (this.scroller.clientHeight - row) / 2 : 8);
        // A long way is faster at once
        const isNear = Math.abs(top - this.scroller.scrollTop) < 2 * this.scroller.clientHeight;
        const isCalm = matchMedia('(prefers-reduced-motion: reduce)').matches;
        this.scroller.scrollTo({ top, behavior: isSmooth && isNear && !isCalm ? 'smooth' : 'instant' });
        this.update();
    }
}
