// The color themes of the Rimokon app, with the same calculations

export const TONES = ['Red', 'Orange', 'Yellow', 'Green', 'Blue', 'Purple', 'Teal', 'Pink'];

/** Used where a theme has no color of that name. */
const STAND = { Teal: 'Blue', Pink: 'Red' };

/** For themes without accent colors of their own. In the order of TONES. */
const OWN_ACCENTS = {
    dark: ['#FF8E7A', '#FFA45C', '#F2C230', '#8BD18A', '#8DBBFF', '#C3A6FF', '#5DD5C8', '#FF93BE'],
    light: ['#B0392B', '#A8480A', '#7D5D00', '#2F7132', '#1F5FB0', '#6D46B8', '#00706A', '#AD2C68']
};

const theme = (id, name, colors) => {
    const [background, surface, text, dim, faint, ...accents] = colors.split(' ').map((c) => '#' + c);
    return { id, name, background, surface, text, dim, faint, accents };
};

/** Monokai Pro is by Wimer Hazenberg (monokai.pro), Gruvbox by Pavel Pertsev (github.com/morhetz/gruvbox). */
const FIXED = {
    dark: [
        theme('warm', 'Warm', '171210 261E1A F5EBE5 B5A299 55463E'),
        theme('neutral', 'Neutral', '141414 242424 F2F2F2 ABABAB 505050'),
        theme('pure', 'Pure black', '000000 1A1A1A F5F5F5 A8A8A8 4A4A4A'),
        theme('monokai_pro', 'Monokai Pro', '2D2A2E 403E41 FCFCFA C1C0C0 727072 FF6188 FC9867 FFD866 A9DC76 78DCE8 AB9DF2'),
        theme('monokai_classic', 'Monokai Classic', '272822 3B3C35 FDFFF1 C0C1B5 6E7066 F92672 FD971F E6DB74 A6E22E 66D9EF AE81FF'),
        theme('monokai_machine', 'Monokai Pro Machine', '273136 3A4449 F2FFFC B8C4C3 6B7678 FF6D7E FFB270 FFED72 A2E57B 7CD5F1 BAA0F8'),
        theme('monokai_octagon', 'Monokai Pro Octagon', '282A3A 3A3D4B EAF2F1 B2B9BD 696D77 FF657A FF9B5E FFD76D BAD761 9CD1BB C39AC9'),
        theme('monokai_ristretto', 'Monokai Pro Ristretto', '2C2525 403838 FFF1F3 C3B7B8 72696A FD6883 F38D70 F9CC6C ADDA78 85DACC A8A9EB'),
        theme('monokai_spectrum', 'Monokai Pro Spectrum', '222222 363537 F7F1FF BAB6C0 69676C FC618D FD9353 FCE566 7BD88F 5AD4E6 948AE3'),
        theme('gruvbox_hard', 'Gruvbox Dark Hard', '1D2021 3C3836 EBDBB2 BDAE93 7C6F64 FB4934 FE8019 FABD2F B8BB26 83A598 D3869B 8EC07C'),
        theme('gruvbox_medium', 'Gruvbox Dark', '282828 3C3836 EBDBB2 BDAE93 7C6F64 FB4934 FE8019 FABD2F B8BB26 83A598 D3869B 8EC07C'),
        theme('gruvbox_soft', 'Gruvbox Dark Soft', '32302F 3C3836 EBDBB2 BDAE93 7C6F64 FB4934 FE8019 FABD2F B8BB26 83A598 D3869B 8EC07C')
    ],
    light: [
        theme('warm', 'Warm', 'FBF6F3 F0E6E0 241A16 6E5D55 C4B3AA'),
        theme('neutral', 'Neutral', 'F8F8F8 EAEAEA 1E1E1E 626262 BDBDBD'),
        theme('pure', 'Pure white', 'FFFFFF EFEFEF 161616 636363 BFBFBF'),
        theme('monokai_light', 'Monokai Pro Light', 'FAF4F2 EDE7E5 29242A 706B6E BFB9BA E14775 E16032 CC7A0A 269D69 1C8CA8 7058BE'),
        theme('gruvbox_hard', 'Gruvbox Light Hard', 'F9F5D7 EBDBB2 3C3836 665C54 BDAE93 9D0006 AF3A03 B57614 79740E 076678 8F3F71 427B58'),
        theme('gruvbox_medium', 'Gruvbox Light', 'FBF1C7 EBDBB2 3C3836 665C54 BDAE93 9D0006 AF3A03 B57614 79740E 076678 8F3F71 427B58'),
        theme('gruvbox_soft', 'Gruvbox Light Soft', 'F2E5BC EBDBB2 3C3836 665C54 BDAE93 9D0006 AF3A03 B57614 79740E 076678 8F3F71 427B58')
    ]
};

export const DEFAULTS = { mode: 'system', dark: 'monokai_pro', light: 'monokai_light', accent: 'Red' };

// --- Calculations ---

const parts = (color) => [1, 3, 5].map((i) => parseInt(color.slice(i, i + 2), 16));
const format = (values) => '#' + values.map((v) => Math.round(v).toString(16).padStart(2, '0')).join('').toUpperCase();

function luminance(color)
{
    const [r, g, b] = parts(color).map((v) => v / 255).map((v) => v <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4);
    return 0.2126 * r + 0.7152 * g + 0.0722 * b;
}

/** From 1 (the same) to 21 (black and white). */
export function contrast(a, b)
{
    const [x, y] = [luminance(a), luminance(b)];
    return (Math.max(x, y) + 0.05) / (Math.min(x, y) + 0.05);
}

/** `color`, made only as much lighter or darker as it takes to be readable on `background`. */
export function readable(color, background, wanted = 4.5)
{
    const towards = contrast('#FFFFFF', background) > contrast('#000000', background) ? '#FFFFFF' : '#000000';
    const end = parts(towards);
    for (let step = 0; step <= 20; step++) {
        const mixed = format(parts(color).map((v, i) => v + (end[i] - v) * step / 20));
        if (contrast(mixed, background) >= wanted) return mixed;
    }
    return towards;
}

function hue(color)
{
    const [r, g, b] = parts(color).map((v) => v / 255);
    const top = Math.max(r, g, b);
    const range = top - Math.min(r, g, b);
    if (range === 0) return 0;
    if (top === r) return ((g - b) / range * 60 + 360) % 360;
    return top === g ? (b - r) / range * 60 + 120 : (r - g) / range * 60 + 240;
}

/** The hue of `color` with another saturation and lightness, from 0 to 1. Greys stay grey. */
function shade(color, saturation, lightness)
{
    const values = parts(color);
    const a = (Math.max(...values) - Math.min(...values) < 20 ? 0 : saturation) * Math.min(lightness, 1 - lightness);
    return format([0, 8, 4].map((n) => {
        const k = (n + hue(color) / 30) % 12;
        return (lightness - a * Math.max(-1, Math.min(k - 3, 9 - k, 1))) * 255;
    }));
}

/** Backgrounds and texts in shades of `accent`. */
function tinted(mode, accent)
{
    const shades = mode === 'dark'
        ? [[.30, .085], [.26, .16], [.25, .94], [.16, .69], [.18, .32]]
        : [[.60, .97], [.45, .91], [.30, .12], [.16, .36], [.22, .73]];
    return theme('tinted', 'Accent color', shades.map(([s, l]) => shade(accent, s, l).slice(1)).join(' '));
}

// --- What is chosen ---

const isCustom = (accent) => accent.startsWith('#');

/** The color `accent` has in a theme. */
export function accentOf(look, mode, accent)
{
    if (isCustom(accent)) return accent;
    const own = look.accents.length ? look.accents : OWN_ACCENTS[mode];
    return own[TONES.indexOf(accent)] ?? own[TONES.indexOf(STAND[accent])] ?? own[0];
}

/** All themes for "dark" or "light". */
export function themesFor(mode, accent)
{
    const fixed = FIXED[mode];
    const color = isCustom(accent) ? accent : OWN_ACCENTS[mode][TONES.indexOf(accent)] ?? OWN_ACCENTS[mode][0];
    return [...fixed.slice(0, 3), tinted(mode, color), ...fixed.slice(3)];
}

/** The CSS variables for the chosen theme. */
export function variables(settings, mode)
{
    const all = themesFor(mode, settings.accent);
    const look = all.find((t) => t.id === settings[mode]) ?? all.find((t) => t.id === DEFAULTS[mode]);
    const accent = readable(accentOf(look, mode, settings.accent), look.background);
    const darkest = mode === 'dark' ? look.background : look.text;
    return {
        background: look.background, surface: look.surface, text: look.text, dim: readable(look.dim, look.surface), faint: look.faint,
        accent, 'on-accent': contrast('#FFFFFF', accent) >= contrast(darkest, accent) ? '#FFFFFF' : darkest
    };
}
