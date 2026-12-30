require_relative 'held_values'

10.times do |i|
  got = [HeldValues.after_protect("a#{i}"), HeldValues.after_ensure("b#{i}"), HeldValues.after_raise("c#{i}"),
         HeldValues.after_catch("d#{i}", false), HeldValues.after_catch("e#{i}", true)]
  p got if i % 9 == 0
  raise got.inspect unless got.flatten.map { |s| s[0, 2] } == ["a#{i}", "b#{i}", "c#{i}", "c#{i}", "d#{i}", "e#{i}"]
end
