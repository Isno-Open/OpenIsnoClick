/* Les mots du domaine, une seule fois. Les formats, eux, sont ceux de schema/ : la page les contrôle avec les schémas. */
import kit from '../generated/kit.json' with { type: 'json' };

export const KIND = { number: 'number', text: 'text', enum: 'enum', binary: 'binary', timestamp: 'timestamp' } as const;
export type Kind = (typeof KIND)[keyof typeof KIND];
export const ITEM = { text: 'text', entity: 'entity', graph: 'graph', gauge: 'gauge', bar: 'bar', shutter: 'shutter', icon: 'icon', box: 'box' } as const;
export type ItemType = (typeof ITEM)[keyof typeof ITEM];
export const MISSING = 'missing';
export const SIDE = 96;

export interface Entity { name: string; kind: Kind; class: string; precision: number; unit: string; words: string[]; label: { fr: string; en: string } }
export interface Color { rgb: number; hex: string }
export type FirmwareId = keyof typeof kit.firmwares;
export interface Firmware { entities: Entity[]; screens: Record<string, string>; sleep: { dim_after: number; dim: number; off_after: number } }
export const FIRMWARES = kit.firmwares as unknown as Record<FirmwareId, Firmware>;
export const COLORS: Record<string, Color> = kit.colors;
export const ICONS: Record<string, number[]> = kit.icons;

export type Rules = Record<string, string[]>;
export type Point = [number, number];
export interface Item {
  type: ItemType; at: Point; size?: Point; text?: string; entity?: string; icon?: string; format?: string; range?: Point; color?: string;
  color_if?: Record<string, string>; when?: Rules; words?: Record<string, string>; empty?: string; align?: 'left' | 'center' | 'right'; width?: number; scale?: number; span_s?: number;
}
export interface Turn { priority: number; when?: Rules; changed?: string[]; for_s?: number }
export interface View { screen: string; size: Point; show?: Turn[]; items: Item[] }
