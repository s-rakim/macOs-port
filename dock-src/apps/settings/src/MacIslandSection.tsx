/**
 * Mac Island & Dock: the island at the top of the screen (MacIsland.exe).
 * Whether it shows lives in config.json's "island" section, like the dock's
 * settings; Faísca and the rest of its own choices are saved by the island
 * itself, so they're read and changed through it (see island.rs).
 */

import { invoke } from "@tauri-apps/api/core";
import { useCallback, useEffect, useState } from "react";
import type { Config } from "./config";
import { Card, Row, Toggle } from "./controls";
import type { Texts } from "./i18n";

interface IslandStatus {
  installed: boolean;
  running: boolean;
  windhawk: boolean;
  values: number[];
}

type PetKey = keyof Texts & `midPet${string}`;

/** Faísca's switches: the island's saved value, its default, the label. */
const PET_SWITCHES: readonly [name: string, usual: number, label: PetKey][] = [
  ["islandPet", 0, "midPetOn"],
  ["islandPetLine", 1, "midPetLine"],
  ["islandPetCare", 0, "midPetCare"],
  ["islandPetGames", 1, "midPetGames"],
  ["islandPetSounds", 0, "midPetSounds"],
  ["islandPetDance", 1, "midPetDance"],
  ["islandPetFollow", 1, "midPetFollow"],
  ["islandPetReacts", 1, "midPetReacts"],
  ["islandPetMoodColor", 1, "midPetMoodColor"],
  ["islandPetGlow", 1, "midPetGlow"],
];
const LIVE_ACTIVITIES: [string, number] = ["islandLiveActivities", 0];
const ASKED: [string, number][] = [...PET_SWITCHES.map(([name, usual]) => [name, usual] as [string, number]), LIVE_ACTIVITIES];

interface Props {
  t: Texts;
  config: Config;
  update: (patch: Partial<Config>) => void;
}

/** "1", 1, true: on. The island reads its settings as numbers. */
function isOn(value: unknown, usual: boolean): boolean {
  if (value === undefined || value === null || value === "") return usual;
  if (typeof value === "boolean") return value;
  return Number(value) !== 0;
}

export function MacIslandSection({ t, config, update }: Props) {
  const [status, setStatus] = useState<IslandStatus | null>(null);
  const [busy, setBusy] = useState(false);
  const [error, setError] = useState<string | null>(null);

  const refresh = useCallback(async () => {
    try {
      setStatus(await invoke<IslandStatus>("island_status", { names: ASKED }));
    } catch (failure) {
      setError(String(failure));
    }
  }, []);

  useEffect(() => {
    void refresh();
    const timer = window.setInterval(() => void refresh(), 2500);
    return () => window.clearInterval(timer);
  }, [refresh]);

  const run = async (command: string, args?: Record<string, unknown>) => {
    setBusy(true);
    setError(null);
    try {
      await invoke(command, args);
    } catch (failure) {
      setError(String(failure));
    } finally {
      setBusy(false);
      void refresh();
    }
  };

  const setValue = (name: string, on: boolean) => {
    setStatus((old) => {
      if (!old) return old;
      const index = ASKED.findIndex(([asked]) => asked === name);
      const values = [...old.values];
      if (index >= 0) values[index] = on ? 1 : 0;
      return { ...old, values };
    });
    void run("island_set", { name, value: on ? 1 : 0 });
  };

  const island = config.island ?? {};
  const shown = isOn(island.showIsland, true);
  const value = (name: string) => {
    const index = ASKED.findIndex(([asked]) => asked === name);
    return status && index >= 0 ? status.values[index] !== 0 : undefined;
  };

  const state = !status
    ? null
    : !status.installed
      ? t.midIslandMissing
      : status.windhawk
        ? t.midIslandWindhawk
        : status.running
          ? t.midIslandRunning
          : shown ? t.midIslandStopped : t.midIslandHidden;

  return (
    <>
      <Card title={t.midIslandGroup}>
        {state ? <p className="card-note row-hint" role="status">{state}</p> : null}
        <Row label={t.midIslandShow} hint={t.midIslandShowHint}>
          <Toggle
            label={t.midIslandShow}
            checked={shown}
            onChange={(on) => update({ island: { ...island, showIsland: on ? 1 : 0 } })}
          />
        </Row>
        <Row label={t.midIslandAll} hint={t.midIslandAllHint}>
          <button
            type="button"
            className="push"
            disabled={busy || !status?.installed || status.windhawk}
            onClick={() => void run("island_open_settings")}
          >
            {t.midIslandOpen}
          </button>
        </Row>
        <Row label={t.midIslandRestart} hint={t.midIslandRestartHint}>
          <button
            type="button"
            className="push"
            disabled={busy || !status?.installed || status.windhawk}
            onClick={() => void run("island_restart")}
          >
            {status?.running ? t.midIslandRestartButton : t.midIslandStartButton}
          </button>
        </Row>
        <Row label={t.midIslandLive} hint={t.midIslandLiveHint}>
          <Toggle
            label={t.midIslandLive}
            checked={value(LIVE_ACTIVITIES[0])}
            disabled={!status?.installed}
            onChange={(on) => setValue(LIVE_ACTIVITIES[0], on)}
          />
        </Row>
        <p className="card-note row-hint">{t.midIslandTheme}</p>
      </Card>

      <Card title={t.midPetGroup}>
        {PET_SWITCHES.map(([name, , label], index) => (
          <Row key={name} label={t[label]}>
            <Toggle
              label={t[label]}
              checked={value(name)}
              disabled={!status?.installed || (index > 0 && value("islandPet") === false)}
              onChange={(on) => setValue(name, on)}
            />
          </Row>
        ))}
        <p className="card-note row-hint">{t.midPetMore}</p>
      </Card>
      {error ? <p className="project-error" role="alert">{error}</p> : null}
    </>
  );
}
