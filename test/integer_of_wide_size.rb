class WideFloat
  def length = 1.0e30
end
class WideString
  def bytesize = "1180591620717411303424"
end
p 2**70
["ab", WideFloat.new].each { |v| p Integer(v.length) }
["abc", WideString.new].each { |v| p Integer(v.bytesize) }
