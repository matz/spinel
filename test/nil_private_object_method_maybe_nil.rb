def helper = :h
class K; def helper = :k; end
def pick(f) = f ? K.new : nil
x = pick(ARGV.size > 5)
p((x.helper rescue :nme))
y = nil
p((y.helper rescue :nme))
