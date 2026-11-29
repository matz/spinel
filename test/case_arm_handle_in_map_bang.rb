# A case in a map! block whose result is a byte-valued String: an arm that
# answers a shared handle (`PAIRS[gr.ord] || gr`, a Hash's String or the
# block's own) is read through its byte face, as a ternary's arm is. The
# generated C assigned the handle into the bytes slot and did not compile.
PAIRS = { 0x7F => '^?', 0x01 => '^A' }
def esc(str)
  str.chars.map! { |gr|
    case gr
    when "\t" then gr
    else PAIRS[gr.ord] || gr
    end
  }.join
end
puts esc("a\tb\x01c\x7F")
