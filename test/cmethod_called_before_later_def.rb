class P
  def self.v = puts("P.v")
end
class T < P
  def self.go = v
  go
  def self.v = puts("T.v")
  go
end
