# a quantifier's pattern over a boxed receiver sets $~, and a class's own === over a Hash is guarded
x = [["z", "k3", "k4"], 1][0]
p x.any?(/k(\d)/), $1
p x.all?(/k(\d)/), $~
p x.none?(/k(\d)/), $1
p x.one?(/k(\d)/), $1
class Ma; def self.===(o) = ($h[:"n#{$h.size}"] = 1; false); end
$h = { a: 1, b: 2 }
%i[any? all? none? one?].each_with_index { |m, i| $h = { a: 1, b: 2 }
  begin
    p(case i when 0 then $h.any?(Ma) when 1 then $h.all?(Ma) when 2 then $h.none?(Ma) else $h.one?(Ma) end)
  rescue => e then p e.class end }
