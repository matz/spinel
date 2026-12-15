# Summarize the combined reports in one pass. Only the pinned programs
# need their own records. Other diagnostics keep at most 20 examples per kind.
BEGIN {
    ns = split(ENVIRON["STRICT_PROGRAMS"], programs)
    nu = split(ENVIRON["STRICT_UCALL_PROGRAMS"], uprograms)
    for (i = 1; i <= ns; i++) pinned[programs[i]] = 1
    for (i = 1; i <= nu; i++) pinned[uprograms[i]] = 1
}

function examples(kind) {
    printf "%s", sample[kind]
}

function program_failed(file, kind) {
    if (!seen[file] || failed[file]) return 1
    if (detail[file,kind]) {
        printf "%s", detail[file,kind]
        return 1
    }
    return 0
}

{
    line = $0
    at = index(line, ": plan-check: ")
    if (!at) {
        at = index(line, ": plan-check-exit: ")
        if (!at) next
        file = substr(line, 1, at-1)
        if (file in pinned) failed[file] = failed[file] line ORS
        next
    }
    file = substr(line, 1, at-1)
    $0 = substr(line, at + length(": plan-check: "))
    kind = $1
    sub(/:$/, "", kind)
    if (file in pinned) {
        seen[file] = 1
        if (kind == "unrecorded" || kind == "ucall-unrecorded")
            detail[file,kind] = detail[file,kind] line ORS
        if (file == "test/call_plan_conversion.rb" && kind == "conversion-agree") helper = 1
    }
    if (++count[kind] <= 20) sample[kind] = sample[kind] line ORS

    if (kind == "ucall-resolver") {
        for (i = 3; i <= 16; i++) if ($i ~ /^[0-9]+$/) resolver[i] += $i
    } else if (kind == "poly-arms") {
        for (i = 2; i <= 12; i += 2) poly[i] += $i
        poly[15] += $15
    } else if (kind == "refuse") {
        gsub(/[(),]/, "")
        for (i = 2; i <= 18; i += 2) refusal[i] += $i
    } else if (kind ~ /^cplan-(served|fallback|conflict|missing)$/) {
        # Keep the small list of codegen sites sorted as they first appear.
        site = $2
        if (!(site in known)) {
            known[site] = 1
            for (i = ++sites; i > 1 && order[i-1] > site; i--) order[i] = order[i-1]
            order[i] = site
        }
        calls[site,kind] += (kind == "cplan-served" ? $3 : 1)
    }
}

END {
    examples("conflict")
    examples("ucall-conflict")
    examples("cplan-conflict")
    examples("cplan-missing")
    examples("unrecorded")
    examples("respecialized")
    examples("ucall-respecialized")
    printf "plan-check: %d conflicts, %d unrecorded, %d respecialized\n", count["conflict"], count["unrecorded"], count["respecialized"]
    printf "plan-check: resolver: codegen %d agree %d differ %d respecialized %d none; inference %d agree %d differ %d none\n",
        resolver[3], resolver[5], resolver[7], resolver[9], resolver[12], resolver[14], resolver[16]
    printf "plan-check: plan readers: %d conflicts, %d fallbacks, %d cplan-missing\n",
        count["cplan-conflict"], count["cplan-fallback"], count["cplan-missing"]
    printf "plan-check: bare calls an emitter answers otherwise: %d\n", count["bare-differs"]
    for (i = 1; i <= sites; i++) {
        site = order[i]
        printf "plan-check:   %s: %d served, %d fallbacks, %d conflicts, %d missing\n", site,
            calls[site,"cplan-served"], calls[site,"cplan-fallback"], calls[site,"cplan-conflict"], calls[site,"cplan-missing"]
    }
    printf "plan-check: conversions: %d agree, %d conflicts\n", count["conversion-agree"], count["conversion-conflict"]
    printf "plan-check: user methods: %d ucall-conflicts, %d ucall-respecialized, %d ucall-virtual, %d ucall-unrecorded, %d ucall-unobserved, %d ucall-unemitted, %d ucall-refused, %d ucall-dynamic\n",
        count["ucall-conflict"], count["ucall-respecialized"], count["ucall-virtual"], count["ucall-unrecorded"],
        count["ucall-unobserved"], count["ucall-unemitted"], count["ucall-refused"], count["ucall-dynamic"]
    examples("poly-conflict")
    printf "plan-check: poly arms: %d switches, %d arms, %d poly-conflicts, %d poly-missing, %d poly-extra; trials %d kept, %d dropped\n",
        poly[2], poly[4], poly[6], poly[8], poly[10], poly[12], poly[15]
    examples("poly-missing")
    examples("poly-extra")
    examples("refuse-wrong")
    printf "plan-check: refusals: %d refuse-ok, %d refuse-wrong, %d refuse-codegen (%d call, %d shape, %d nomethod, %d string-copy, %d feature), %d refuse-unreached\n",
        refusal[2], refusal[4], refusal[6], refusal[8], refusal[10], refusal[12], refusal[14], refusal[16], refusal[18]
    examples("iter-row-error")
    printf "plan-check: iterator rows: %d errors\n", count["iter-row-error"]
    examples("name-index")
    printf "plan-check: name index: %d differences\n", count["name-index"]

    for (i = 1; i <= ns; i++) {
        file = programs[i]
        if (!program_failed(file, "unrecorded")) continue
        if (!seen[file]) print "plan-check: strict program " file " did not compile or is missing"
        else if (failed[file]) printf "%splan-check: strict program %s did not compile\n", failed[file], file
        errors++
    }
    for (i = 1; i <= nu; i++) {
        file = uprograms[i]
        if (program_failed(file, "ucall-unrecorded")) {
            print "plan-check: strict user program " file " failed"
            errors++
        }
    }
    if (!helper) {
        print "plan-check: strict conversion program lost its helper record"
        errors++
    }
    printf "plan-check: strict programs: %d failures\n", errors
    exit (errors || count["conversion-conflict"] || count["conflict"] || count["unrecorded"] ||
        count["respecialized"] || count["ucall-conflict"] || count["ucall-respecialized"] ||
        count["cplan-conflict"] || count["cplan-fallback"] || count["cplan-missing"] ||
        count["poly-conflict"] || count["poly-missing"] || count["poly-extra"] ||
        count["refuse-wrong"] || count["iter-row-error"] || count["name-index"])
}
