/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  Muhammad Hassan Raza <raihassanraza10@gmail.com>
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 *
 * In addition, as a special exception, the copyright holders give permission to
 * link this program with the OpenSSL project's "OpenSSL" library (or with
 * modified versions of it that use the same license as the "OpenSSL" library),
 * and distribute the linked executables. You must obey the GNU General Public
 * License in all respects for all of the code used other than "OpenSSL".  If you
 * modify file(s), you may extend this exception to your version of the file(s),
 * but you are not obligated to do so. If you do not wish to do so, delete this
 * exception statement from your version.
 */

"use strict";

window.qBittorrent ??= {};
window.qBittorrent.ShareLimits ??= (() => {
    const exports = () => {
        return {
            ShareLimitsEditor: ShareLimitsEditor,
            parentCategoryName: parentCategoryName
        };
    };

    const UseDefaultLimit = -2;
    const NoLimit = -1;

    // `app/preferences` reports the global share limit action as the raw enum value
    const ShareLimitActionNames = ["Stop", "Remove", "EnableSuperSeeding", "RemoveWithContent"];

    // `Session::parentCategoryName()`: the text before the last separator, so a name whose
    // only separator is the first character has no parent name
    const parentCategoryName = (categoryName) => {
        const separatorIndex = categoryName.lastIndexOf("/");
        return (separatorIndex >= 0) ? categoryName.substring(0, separatorIndex) : "";
    };

    const globalShareLimits = () => {
        const pref = window.parent.qBittorrent.Cache.preferences.get();
        return {
            ratioLimit: pref.max_ratio,
            seedingTimeLimit: pref.max_seeding_time,
            inactiveSeedingTimeLimit: pref.max_inactive_seeding_time,
            minSeedCountLimit: pref.min_seed_count,
            shareLimitsMode: pref.share_limits_mode,
            shareLimitAction: ShareLimitActionNames[Number(pref.max_ratio_act)]
        };
    };

    // `SessionImpl::categoryShareLimits()`: each limit a category leaves unset is taken from
    // its parent category, and from the global settings once the chain runs out
    const categoryShareLimits = (categoryName) => {
        if (categoryName === "")
            return globalShareLimits();

        const own = window.parent.qBittorrent.Client.categoryMap.get(categoryName) ?? {};
        const parent = categoryShareLimits(parentCategoryName(categoryName));
        const resolve = (limit, unset, parentLimit) => (((limit === undefined) || (limit === null) || (limit === unset)) ? parentLimit : limit);
        return {
            ratioLimit: resolve(own.ratioLimit, UseDefaultLimit, parent.ratioLimit),
            seedingTimeLimit: resolve(own.seedingTimeLimit, UseDefaultLimit, parent.seedingTimeLimit),
            inactiveSeedingTimeLimit: resolve(own.inactiveSeedingTimeLimit, UseDefaultLimit, parent.inactiveSeedingTimeLimit),
            minSeedCountLimit: resolve(own.minSeedCountLimit, UseDefaultLimit, parent.minSeedCountLimit),
            shareLimitsMode: resolve(own.shareLimitsMode, "Default", parent.shareLimitsMode),
            shareLimitAction: resolve(own.shareLimitAction, "Default", parent.shareLimitAction)
        };
    };

    // Drives the share limit controls of a dialog, the counterpart of `TorrentShareLimitsWidget`
    // in the GUI. The IDs of the controls start with `idPrefix`
    class ShareLimitsEditor {
        #fields;
        #modeElem;
        #actionElem;
        #inheritedLimits = {};

        constructor(idPrefix) {
            this.#fields = [
                ["ratioLimit", "RatioLimit", "1.00"],
                ["seedingTimeLimit", "SeedingTimeLimit", "1440"],
                ["inactiveSeedingTimeLimit", "InactiveSeedingTimeLimit", "1440"],
                ["minSeedCountLimit", "MinSeedCountLimit", "10"]
            ].map(([limitKey, id, initialValue]) => ({
                limitKey: limitKey,
                modeElem: document.getElementById(`${idPrefix}${id}Mode`),
                valueElem: document.getElementById(`${idPrefix}${id}`),
                initialValue: initialValue,
                customValue: initialValue
            }));
            this.#modeElem = document.getElementById(`${idPrefix}ShareLimitsMode`);
            this.#actionElem = document.getElementById(`${idPrefix}ShareLimitAction`);

            for (const field of this.#fields) {
                field.modeElem.addEventListener("change", (event) => {
                    // remember the custom value in case the user switches back to it
                    if (!field.valueElem.disabled && (field.valueElem.value !== ""))
                        field.customValue = field.valueElem.value;
                    this.#updateValue(field);
                });
            }
        }

        #updateValue(field) {
            field.valueElem.disabled = (field.modeElem.value !== "custom");
            switch (field.modeElem.value) {
                case "custom":
                    field.valueElem.value = field.customValue;
                    break;
                case "default":
                    field.valueElem.value = this.#inheritedValueText(field.limitKey);
                    break;
                default:
                    field.valueElem.value = "";
                    break;
            }
        }

        #inheritedValueText(limitKey) {
            const limit = this.#inheritedLimits[limitKey];
            // it's undefined when the preferences couldn't be fetched
            if ((limit === undefined) || (limit < 0))
                return "";
            return (limitKey === "ratioLimit") ? limit.toFixed(2) : String(limit);
        }

        // a limit left unset is inherited from the category when there is one and from the
        // global settings otherwise, so name the source the way the GUI does and show the
        // value that will be used
        setInheritedCategory(categoryName) {
            const isInheritedFromCategory = (categoryName !== "");
            this.#inheritedLimits = categoryShareLimits(categoryName);

            const inheritedFromLabel = isInheritedFromCategory
                ? "QBT_TR_JS(From category)QBT_TR[CONTEXT=TorrentShareLimitsWidget]"
                : "QBT_TR_JS(Default)QBT_TR[CONTEXT=TorrentShareLimitsWidget]";

            for (const field of this.#fields) {
                field.modeElem.options[0].textContent = inheritedFromLabel;
                // a value being typed has to survive a change of the category
                if (field.modeElem.value === "default")
                    this.#updateValue(field);
            }

            const setInheritedLabel = (selectElem, inheritedValue) => {
                const inheritedOption = Array.prototype.find.call(selectElem.options, (option) => option.value === inheritedValue);
                if ((inheritedOption === undefined) || (inheritedValue === "Default")) {
                    selectElem.options[0].textContent = inheritedFromLabel;
                    return;
                }
                selectElem.options[0].textContent = (isInheritedFromCategory
                    ? "QBT_TR_JS(From category (%1))QBT_TR[CONTEXT=TorrentShareLimitsWidget]"
                    : "QBT_TR_JS(Default (%1))QBT_TR[CONTEXT=TorrentShareLimitsWidget]").replace("%1", inheritedOption.textContent);
            };

            setInheritedLabel(this.#modeElem, this.#inheritedLimits.shareLimitsMode);
            setInheritedLabel(this.#actionElem, this.#inheritedLimits.shareLimitAction);
        }

        setLimits(limits) {
            for (const field of this.#fields) {
                const limit = limits[field.limitKey] ?? UseDefaultLimit;
                field.customValue = field.initialValue;
                switch (limit) {
                    case UseDefaultLimit:
                        field.modeElem.value = "default";
                        break;
                    case NoLimit:
                        field.modeElem.value = "unlimited";
                        break;
                    default:
                        field.modeElem.value = "custom";
                        field.customValue = limit;
                        break;
                }
                this.#updateValue(field);
            }
            this.#modeElem.value = limits.shareLimitsMode ?? "Default";
            this.#actionElem.value = limits.shareLimitAction ?? "Default";
        }

        // the server takes -1 and -2 as the "unlimited" and "default" sentinels, so they
        // must not be accepted as custom values
        isValid() {
            return this.#fields.every(({ limitKey, modeElem, valueElem }) => {
                if (modeElem.value !== "custom")
                    return true;

                const { rangeOverflow, rangeUnderflow, stepMismatch } = valueElem.validity;
                return (valueElem.value !== "") && !rangeOverflow && !rangeUnderflow
                    // a ratio can be more precise than the step of its input
                    && (!stepMismatch || (limitKey === "ratioLimit"));
            });
        }

        getLimits() {
            const limits = {
                shareLimitsMode: this.#modeElem.value,
                shareLimitAction: this.#actionElem.value
            };
            for (const { limitKey, modeElem, valueElem } of this.#fields) {
                switch (modeElem.value) {
                    case "default":
                        limits[limitKey] = UseDefaultLimit;
                        break;
                    case "unlimited":
                        limits[limitKey] = NoLimit;
                        break;
                    default:
                        limits[limitKey] = Number(valueElem.value);
                        break;
                }
            }
            return limits;
        }
    }

    return exports();
})();
Object.freeze(window.qBittorrent.ShareLimits);
