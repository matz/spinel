# A file required by the program before sp_graph_boot loads its boot library
# passes SP_FILE_BOOT to its own required files, so boxed v.method(:zz)
# raises NameError as in CRuby.
require "unicode_normalize/normalize"

def try_bind(v, tag)
  m = v.method(:zz)
  puts "#{tag}: bound #{m.name}"
rescue NameError => e
  puts "#{tag}: #{e.class} #{e.name.inspect}"
end

[nil, 1, "s", [1]].each_with_index { |v, i| try_bind(v, i) }
p "e\u0301".unicode_normalize == "\u00e9"
