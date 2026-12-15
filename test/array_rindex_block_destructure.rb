# Array#rindex with a block of several parameters splats each element across
# them, as Array#index and #find_index already do.

stack = [["div", 1], ["p", 2], ["div", 3]]
name = "div"
p stack.rindex { |n, _| n == name }
p stack.rindex { |_, i| i == 2 }
p stack.rindex { |n, _, z| z.nil? && n == "p" }
p stack.rindex { |n, _| n == "none" }
p stack.rindex { |(n, i)| n == "p" && i == 2 }
p stack.rindex { |e| e[1] == 1 }
p stack.index { |n, _| n == name }

pairs = [[1, 2], [3, 4], [1, 9]]
p pairs.rindex { |a, b| a == 1 && b > 2 }

mixed = [["a", 1], "b", ["c", 2]]
p mixed.rindex { |n, _| n == "b" }
p mixed.rindex { |_, i| i == 1 }

# the innermost open tag that a closing one matches
open_tags = []
matched = []
%w[div p /p span /div].each do |t|
  if t.start_with?("/")
    idx = open_tags.rindex { |n, _| n == t[1..] }
    matched << open_tags.delete_at(idx) if idx
  else
    open_tags << [t, open_tags.size]
  end
end
p matched, open_tags
