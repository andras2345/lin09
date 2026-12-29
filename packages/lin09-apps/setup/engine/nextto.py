# SPDX-License-Identifier: GPL-2.0-or-later
"""Finds out whether and where Lin09 can be installed next to the systems that are there."""

from change import KEEP, KEEP_OTHERS, SHRINKABLE, SMALLEST_PLACE, WINDOWS_ASLEEP

LOCKED = {
    "BitLocker": "{name} protects its drive with BitLocker, so setup can't make room there. In Windows, open Disk "
                 "Management, right-click drive C: and choose Shrink Volume. Then start this setup again: it uses "
                 "the unallocated space.",
    "crypto_LUKS": "The drive of {name} is encrypted, so setup can't make room there. Make its partition smaller in "
                   "that system, or choose Custom.",
    "LVM2_member": "The drive of {name} uses LVM, which setup can't make smaller. Make room in that system, or "
                   "choose Custom.",
}


def systems(drives):
    """All systems with the drive and the partition where they are."""
    found = []
    for drive in drives:
        parts = [part for part in drive["partitions"] if "path" in part]
        if drive.get("whole"):
            parts.append(drive["whole"] | {"path": drive["path"]})
        for part in parts:
            system = part.get("system")
            if not system and part.get("fs") == "BitLocker" and part["size"] > 20 * 1000 ** 3:
                system = {"kind": "windows", "name": "Windows"}
            elif not system and part.get("fs") in ("crypto_LUKS", "LVM2_member"):
                system = {"kind": "locked", "name": "the encrypted system" if part["fs"] == "crypto_LUKS"
                          else "the other Linux system"}
            if system:
                found.append(system | {"drive": drive["path"], "partition": part["path"], "fs": part["fs"]})
    return found


def starts_like(drive, firmware):
    """True if the systems of this drive start in the same way as the stick: UEFI or the older BIOS."""
    efi = any(part.get("efi") for part in drive["partitions"])
    return efi if firmware == "uefi" else not (efi and drive["table"] == "gpt")


def has_numbers(drive, logical):
    """An old MBR table must still have room for two more partitions."""
    if drive["table"] != "mbr" or logical:
        return True
    primaries = [part for part in drive["partitions"] if "number" in part and part["number"] <= 4]
    extended = any(part.get("extended") for part in primaries)
    return len(primaries) <= 2 or (len(primaries) == 3 and not extended)


def names(found):
    """The names for "Install next to …", each only once."""
    result = []
    for system in found:
        if system["name"] not in result:
            result.append(system["name"])
    return result


def next_to(scan):
    drives, firmware = scan["drives"], scan["firmware"]
    found = systems(drives)
    answer = {"names": names(found), "possible": False, "why": "", "places": []}
    if not found:
        answer["why"] = "Setup found no other system on the drives of this computer."
        return answer
    with_system = {system["drive"] for system in found}
    fitting = [drive for drive in drives if starts_like(drive, firmware) or drive["path"] not in with_system]
    if not any(drive["path"] in with_system for drive in fitting):
        old, new = ("the older BIOS mode", "UEFI mode") if firmware == "uefi" else ("UEFI mode", "the older BIOS mode")
        hint = "without UEFI" if firmware == "uefi" else "with UEFI"
        answer["why"] = (f"{answer['names'][0]} starts in {old}, but this stick was started in {new}. Restart the "
                         f"computer, open its boot menu and choose the entry of the stick {hint} in its name.")
        return answer

    reasons = []
    for drive in fitting:
        if drive["external"] and drive["path"] not in with_system:
            continue
        for part in drive["partitions"]:
            if part.get("gap"):
                if part["size"] >= SMALLEST_PLACE and has_numbers(drive, part.get("logical")):
                    answer["places"].append({"kind": "free", "drive": drive["path"], "start": part["start"],
                                             "size": part["size"], "room": part["size"]})
                continue
            place, reason = shrinkable(drive, part, found)
            if place:
                answer["places"].append(place)
            elif reason:
                reasons.append(reason)
    answer["places"].sort(key=lambda place: (place["kind"] != "free", place["drive"] not in with_system,
                                             -place["room"]))
    answer["possible"] = bool(answer["places"])
    if not answer["possible"]:
        answer["why"] = max(reasons)[1] if reasons else no_room(answer["names"])
    return answer


def no_room(found):
    several = " and ".join(found) if len(found) < 3 else "the other systems"
    return (f"There is not enough free room next to {several}. Lin09 needs at least 20 GB. Delete files that you "
            "don't need, and start this setup again.")


def shrinkable(drive, part, found):
    """A partition as a place for Lin09, or the reason against it with its weight."""
    system = next((system for system in found if system["partition"] == part["path"]), None)
    if part.get("extended") or part.get("efi") or part.get("biosboot"):
        return None, None
    if part["fs"] in LOCKED:
        return None, (2, LOCKED[part["fs"]].format(name=system["name"] if system else "the other system")) \
            if part["size"] > SMALLEST_PLACE else None
    if part["fs"] not in SHRINKABLE or part["free"] is None:
        if system:
            return None, (1, f"{system['name']} uses a file system that setup can't make smaller. Choose Custom to use "
                          "another place.")
        return None, None
    room = part["free"] - KEEP.get(part["fs"], KEEP_OTHERS)
    if room < SMALLEST_PLACE:
        return None, None
    if (part["system"] or {}).get("asleep"):
        return None, (3, WINDOWS_ASLEEP)
    if not has_numbers(drive, part.get("logical")):
        return None, (2, "The drive already has four partitions, which is the most that its partition table allows. "
                      "Choose Custom to delete one that you don't need.")
    return {"kind": "shrink", "drive": drive["path"], "partition": part["path"], "size": part["size"], "room": room,
            "system": system["name"] if system else ""}, None
