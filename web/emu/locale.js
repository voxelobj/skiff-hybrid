// SPDX-License-Identifier: GPL-3.0-only
export const language = new URLSearchParams(globalThis.location?.search).get('lang') === 'ru' ? 'ru' : 'en';

export function translate(english, russian) {
  return language === 'ru' ? russian : english;
}
