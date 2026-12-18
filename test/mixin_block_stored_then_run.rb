# A method that stores its block and then runs it, or a block that
# redefines the method it is passed to before an include, still runs the
# include: the included module's hook fires for the class.
module M
  def self.included(base) = (puts "M into #{base}")
end

class Stored
  def self.run(&b)
    @blk = b
    @blk.call
  end
  run { include M }
end

class Redefined
  def self.run = yield
  run do
    def self.run(&b) = (@blk = b)
    include M
  end
end

class StoredTwice
  def self.run(&b)
    @first = b
    @second = b
    @first.call
  end
  run { include M }
end

class RunLater
  def self.run(&b)
    @blk = b
  end
  def self.go
    @blk.call
  end
  run { include M }
  go
end

class ReadByGet
  def self.run(&b)
    @blk = b
  end
  def self.go
    instance_variable_get(:@blk).call
  end
  run { include M }
  go
end

class StoredThenGet
  def self.run(&b)
    @blk = b
    instance_variable_get(:@blk).call
  end
  run { include M }
end
