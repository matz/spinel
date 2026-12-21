# Freshly returned Hashes from JSON.parse, StringScanner, MatchData, Regexp,
# OpenStruct, GC.stat, and Signal.list accept heterogeneous key/value mutations
# (transform_keys!, []=, delete, merge!) and Hash[].
require "json"
require "strscan"
require "ostruct"

h1 = JSON.parse('{"a":1,"nested":{"b":2}}')
p [h1.keys.first.frozen?, h1["nested"].keys.first.frozen?]
h1.transform_keys!(&:to_sym)
h1[:nested].transform_keys!(&:to_sym)
h1["extra"] = 3
p h1

h2 = JSON.parse('{"a":1,"nested":{"b":2}}', symbolize_names: true)
h2.transform_keys!(&:to_s)
h2["nested"].transform_keys!(&:to_s)
h2[:extra] = 4
p h2

s = StringScanner.new("hello 42")
s.scan(/(?<word>\w+) (?<num>\d+)/)
sc = s.named_captures
sc.transform_keys!(&:to_sym)
sc["extra"] = 99
p sc

m = /(?<a>foo)(?<b>bar)/.match("foobar")
mc = m.named_captures
mc.transform_keys!(&:to_sym)
mc["c"] = "baz"
p mc

mcs = m.named_captures(symbolize_names: true)
mcs.transform_keys!(&:to_s)
mcs[:c] = "qux"
p mcs

dk = m.deconstruct_keys([:a, :b])
dk.transform_keys!(&:to_s)
p dk

rc = /(?<a>x)(?<b>y)/.named_captures
rc.transform_keys!(&:to_sym)
p rc

os = OpenStruct.new(x: 1, y: 2).to_h
os.transform_keys!(&:to_s)
os[:z] = 3
p os

gs = GC.stat
gs["custom_key"] = :val
p gs["custom_key"]

sl = Signal.list
sl[:custom_sig] = 999
p sl[:custom_sig]
p Hash[sl][:custom_sig]
