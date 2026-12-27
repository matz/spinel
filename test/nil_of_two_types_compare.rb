# A method's nil is eql?, equal? and === to a nil which another method holds in
# a different type.
def int(f) = f ? nil : 1
def flt(f) = f ? nil : 1.0
def str(f) = f ? nil : "a"
def ary(f) = f ? nil : [1]
def hsh(f) = f ? nil : {}

[true, false].each do |f|
  p [int(f).eql?(flt(f)), str(f).eql?(int(f)), ary(f).eql?(flt(f)), hsh(f).eql?(int(f))]
  p [int(f).equal?(str(f)), flt(f).equal?(ary(f)), str(f).equal?(hsh(f))]
  p [int(f) === int(f), flt(f) === flt(f), int(f) === flt(f), str(f) === int(f), ary(f) === str(f)]
end

[[int(true), "int"], [int(false), "one"]].each do |_, name|
  f = name == "int"
  case str(f)
  when int(f) then puts "#{name}: int"
  when flt(f) then puts "#{name}: flt"
  else puts "#{name}: none"
  end
  p(case str(f)
    when ary(f) then :ary
    when hsh(f) then :hsh
    end)
  p(case str(f)
    when hsh(f) then :hsh
    end)
end

# Each side runs once, the receiver first.
def left = (puts "left"; str(true))
def right = (puts "right"; int(true))
p left.eql?(right)
p left === right

# A side which hoists statements runs after the side before it, an Integer and a
# Float compare exactly, and an empty Array takes the nil check too.
def one = (puts "one"; [1])
p left.eql?([*one, *one])
p left.eql?({ k: one })

def wide(f) = f ? nil : 9007199254740993 # spinel: int64
def near(f) = f ? nil : 9007199254740992.0
p wide(false) === near(false), near(false) === wide(false), wide(true) === near(true)

def empty(f) = f ? nil : []
[true, false].each do |f|
  case str(f)
  when empty(f) then puts "empty"
  else puts "none"
  end
end
