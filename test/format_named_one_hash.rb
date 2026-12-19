def try
  p yield
rescue => e
  p [e.class, e.message]
end
try { format("%<y>d", 2015) }
try { format("%{y}", 1) }
try { format("%<y>d", { y: 1 }, 2) }
try { format("%{y}", nil) }
try { format("%{y}") }
try { "%<y>d" % [2015] }
try { "%<y>d" % [{ y: 3 }] }
try { "%<y>d" % { y: 4 } }
try { format("%<y>s", { "y" => 1 }) }
try { format("%{y}", { z: 1 }) }
try { format("%<y>05.1f|%{z}", { y: 2.25, z: "w" }) }
h = [{ y: 5 }, 6][ARGV.size]
try { format("%<y>d", h) }
