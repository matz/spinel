# A path made from binary text that is not ASCII is binary text: it equals the same bytes.
dir = "/srv/caf\u00E9".b
bytes = "/srv/caf\u00E9/a.txt".b
p File.join(dir, "a.txt".b) == bytes
p File.join(dir, "a.txt".b).encoding
p File.dirname(bytes) == dir
p File.basename("/x/caf\u00E9".b) == "caf\u00E9".b
p File.extname("/x/a.caf\u00E9".b) == ".caf\u00E9".b
p File.expand_path(bytes) == bytes
