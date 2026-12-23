# Psych.safe_load / load / unsafe_load with freeze: true recursively freezes
# loaded Strings, Arrays, and Hashes (preserving alias identity and leaving
# empty-document fallbacks unfrozen).
require "psych"

d = Psych.safe_load("a: [1, \"hi\", {b: \"yo\"}]\n", freeze: true)
p [d.frozen?, d["a"].frozen?, d["a"][1].frozen?, d["a"][2].frozen?, d["a"][2]["b"].frozen?, d.keys.first.frozen?]

# Symbolized keys with freeze: true
ds = Psych.safe_load("en:\n  hello: world\n", symbolize_names: true, freeze: true)
p [ds.frozen?, ds[:en].frozen?, ds[:en][:hello].frozen?, ds[:en][:hello]]

# Aliases keep identity and are frozen
al = Psych.safe_load("a: &a [\"x\"]\nb: *a\n", aliases: true, freeze: true)
p [al.frozen?, al["a"].frozen?, al["a"][0].frozen?, al["b"].equal?(al["a"])]

# Empty document returns fallback unmodified
fb = []
r = Psych.safe_load("", fallback: fb, freeze: true)
p [r.equal?(fb), r.frozen?]

# Psych.load and Psych.unsafe_load forward freeze: true
l = Psych.load("k: v\n", freeze: true)
u = Psych.unsafe_load("k: [\"v\"]\n", freeze: true)
p [l.frozen?, l["k"].frozen?, u.frozen?, u["k"].frozen?, u["k"][0].frozen?]
