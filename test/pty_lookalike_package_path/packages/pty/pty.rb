# a program's own file at a path that ends like the pty package's
module Custom
  def self.spawn = yield(1)
  def self.__spawn_block = yield(2)
end
