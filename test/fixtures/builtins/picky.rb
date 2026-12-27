# (the program's own file, though its directory is called builtins)
module Extra
  def extra = :extra
end
class Picky
  def self.include?(m) = true
  include Extra unless include?(Extra)
end
