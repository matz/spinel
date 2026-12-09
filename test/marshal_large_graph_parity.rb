# spinel: int64
# spinel: gc-stress
# spinel: share
# Marshal.dump / Marshal.load parity over large graphs: object-link hash table
# growth with interleaved identity-less records (Floats, Bignums), symbol-link
# hash table growth with repeats and embedded NULs, bulk byte/string copies,
# nested objects/ivars, cycles, and truncated-stream error handling.

class MNode
  attr_accessor :name, :tag, :val, :child
  def initialize(name, tag, val, child)
    @name = name
    @tag = tag
    @val = val
    @child = child
  end
end

# 1. Many distinct & shared strings/objects interleaved with identity-less records
#    (Floats and >31-bit integers / Bignums), forcing multiple hash-table resizes.
strs = Array.new(300) { |i| +"item_#{i}_payload_#{"x" * (i % 17)}" }
syms = Array.new(250) { |i| :"sym_key_#{i}" }
shared_s = +"shared_target"
shared_a = [10, 20, shared_s]
shared_node = MNode.new(shared_s, :node_tag, 2**40 + 7, nil)
shared_node.child = shared_node  # self-cycle

graph = [
  strs,
  syms,
  syms.reverse,
  1.5,
  -0.0,
  Float::INFINITY,
  -Float::INFINITY,
  shared_s,
  2**40,
  -2**40,
  2**200 + 12345,
  -(2**150 + 7),
  shared_s,
  shared_a,
  strs[0],
  strs[150],
  strs[299],
  shared_a,
  shared_node,
  shared_node,
  MNode.new(strs[42], syms[200], -2**130 - 9, shared_node)
]

dumped = Marshal.dump(graph)
loaded = Marshal.load(dumped)

p dumped.bytesize
p loaded[0].length
p loaded[0][0], loaded[0][150], loaded[0][299]
p loaded[1].length
p loaded[1][0], loaded[1][125], loaded[1][249]
p loaded[2][0] == loaded[1][249], loaded[2][249] == loaded[1][0]
p loaded[3], loaded[4], loaded[5], loaded[6]
p loaded[7] == "shared_target", loaded[7].equal?(loaded[12])
p loaded[8], loaded[9], loaded[10], loaded[11]
p loaded[13].equal?(loaded[17]), loaded[13][2].equal?(loaded[7])
p loaded[14].equal?(loaded[0][0])
p loaded[15].equal?(loaded[0][150])
p loaded[16].equal?(loaded[0][299])
p loaded[18].equal?(loaded[19])
p loaded[18].child.equal?(loaded[18])
p loaded[18].name.equal?(loaded[7])
p loaded[18].tag, loaded[18].val
p loaded[20].name.equal?(loaded[0][42])
p loaded[20].tag == syms[200], loaded[20].val
p loaded[20].child.equal?(loaded[18])

# 2. Embedded NULs in Strings (UTF-8 and binary) and Symbols, plus empty Symbol
nul_str = "ab\x00cd\x00ef"
bin_str = "\x00\x01\xff\x80\x00".b
empty_sym = "".to_sym
nul_sym1 = "a\x00b".to_sym
nul_sym2 = "a\x00c".to_sym
plain_a = :a
only_nul = "\x00".to_sym

nul_pack = [nul_str, bin_str, empty_sym, plain_a, nul_sym1, nul_sym2, nul_sym1, empty_sym, only_nul, only_nul]
nul_dump = Marshal.dump(nul_pack)
nul_load = Marshal.load(nul_dump)
p nul_dump
p nul_load[0] == nul_str, nul_load[0].bytesize
p nul_load[1] == bin_str, nul_load[1].bytesize, nul_load[1].encoding.name
p nul_load[2] == empty_sym, nul_load[2] == nul_load[7]
p nul_load[3] == plain_a
p nul_load[4] == nul_sym1, nul_load[4] == nul_load[6], nul_load[4] != plain_a, nul_load[4] != nul_load[5]
p nul_load[5] == nul_sym2
p nul_load[8] == only_nul, nul_load[8] == nul_load[9], nul_load[8] != empty_sym

# 3. NaN float round-trip
nan_rt = Marshal.load(Marshal.dump([Float::NAN, shared_s, shared_s]))
p nan_rt[0].nan?, nan_rt[1].equal?(nan_rt[2])

# 4. Truncated string record raises ArgumentError
begin
  Marshal.load("\x04\b\"\x10abc".b)
  puts "no raise"
rescue ArgumentError
  puts "truncated ArgumentError"
end
