require "yaml"

Psych.add_builtin_type("omap") { |type, val| [type, val] }
entry = Psych.domain_types["tag:yaml.org,2002:omap"]
p [entry[0], entry[1].call("omap", [1, 2])]

Psych.add_domain_type("example.com,2026", "widget") { |type, val| "#{type}:#{val}" }
d1 = Psych.domain_types["tag:example.com,2026:widget"]
d2 = Psych.domain_types["tag:widget"]
p [d1[0], d2[0], d1[1].call("w", 7), d2[1].call("w", 9)]

removed = Psych.remove_type("tag:widget")
p [removed[0], Psych.domain_types.key?("tag:widget"), Psych.domain_types.key?("tag:example.com,2026:widget")]

class PsychTagSample; end
Psych.add_tag("!sample", PsychTagSample)
p [Psych.load_tags["!sample"], Psych.dump_tags[PsychTagSample]]
