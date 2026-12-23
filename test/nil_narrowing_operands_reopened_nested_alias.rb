# NilClass reopened inside Object's body, which opens under another name.
Q = Object
class Q
  class NilClass
    def *(other) = 5
  end
end

def pick(i) = i > 5 ? i : nil

def scaled(i)
  k = pick(i)
  r = k * 3
  puts(k.nil? ? "nil" : "int")
  p r
  k
end

[9, 1].each { |i| p scaled(i) }
