# The query and the fragment written to a URI, or handed to build, are
# Strings. A number, a Symbol or a Hash is refused.
require "uri"
def try
  p yield
rescue NoMethodError => e
  puts e.message
end
def write
  u = URI("http://h/p?q#f")
  yield u
  u.to_s
end
try { write { |u| u.query = 5 } }
try { write { |u| u.fragment = 5 } }
try { write { |u| u.query = :a } }
try { write { |u| u.query = "x=1\n" } }
try { write { |u| u.query = nil } }
try { write { |u| u.fragment = nil } }
try { write { |u| u.query = false } }
try { URI::HTTP.build(host: "h", query: { a: 1 }).to_s }
try { URI::HTTP.build(host: "h", query: "a=1", fragment: "z").to_s }
