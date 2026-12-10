# A program's own PTY module with a __spawn_block of its own: its spawn
# with a block is its own spawn, not the pty package's block form
module PTY
  def self.spawn
    yield 1
  end
  def self.__spawn_block
    yield 2
  end
end
p PTY.spawn { |x| x }
