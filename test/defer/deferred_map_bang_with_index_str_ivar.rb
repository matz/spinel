# Compiled with --defer-refusals: map!.with_index on a typed String ivar Array
# whose block yields an Integer must not emit sp_strface_h_bytes(1LL); it is
# refused at compile time (and raises NotImplementedError under --defer-refusals).
# spinel: defer-refusals: 1:before
# spinel: defer-message: map!.with_index with a non-String block value on a String Array
puts "before"
@s = ["a"]
@s.map!.with_index { |x, i| 1 }
p @s
