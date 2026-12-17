# A break of Hash.new's default block: the block is a proc with its own
# frame (LocalJumpError where it runs), a nested loop or block keeps its break.
q = Hash.new { |hh, k| if ARGV.size > 99 then break 1 end; k.to_s }
p q[:a]
p q.size
r = Hash.new { |hh, k| hh[k] = [1, 2, 3].each { |x| break x * 10 if x == 2 } }
p r[:b], r
s = Hash.new { |hh, k| i = 0; while true; i += 1; break if i > k; end; i }
p s[3]
def mk = Hash.new { |hh, k| break :out if k == :z; k }
h = mk
p h[:y]
begin
  p h[:z]
rescue LocalJumpError => e
  p e.class, e.reason, e.exit_value
end
