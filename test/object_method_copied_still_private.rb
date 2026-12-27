# A call on another receiver finds Object's method private, whatever the copies the bare calls run
def bump(i) = @n = (@n || 0) + i
class K; def go(i) = bump(i); end
class Z; def bump(i) = i * 2; end
class Y; end
p bump(1), K.new.go(2), Z.new.bump(3)
[Z.new, Y.new, K.new, nil, 1].each { |x| begin; p x.bump(4); rescue NoMethodError => e; puts e.message.sub(/0x\h+/, ""); end }
p bump(5)
