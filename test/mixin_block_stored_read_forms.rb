# A method that stores its block keeps the mixin hook when the stored block can run by a form the record does not
# model: a read in a method above or below the class, in a module the class extends or in a method of Module, an
# attr_reader, an `||=`, the stored value used where it is written, and a live super behind a shadowed parameter.
# A block that is only stored does not run, and the class does not get the module.
module M
  def self.included(base) = (puts "M into #{base}")
end

class InheritedBase
  def self.go
    @blk_a.call
  end
end

class InheritedRead < InheritedBase
  def self.run(&b)
    @blk_a = b
  end
  run { include M }
  go
end

class SubBase
  def self.run(&b)
    @blk_b = b
  end
end

class SubRead < SubBase
  def self.go = @blk_b.call
  run { include M }
  go
end

module Runner
  def go = @blk_c.call
end

class ExtRead
  extend Runner
  def self.run(&b)
    @blk_c = b
  end
  run { include M }
  go
end

class Module
  def run_kept = @blk_d.call
end

class ModuleRead
  def self.run(&b)
    @blk_d = b
  end
  run { include M }
  run_kept
end

class ReaderAttr
  class << self
    attr_reader :blk_e
  end
  def self.run(&b)
    @blk_e = b
  end
  run { include M }
  blk_e.call
end

class OrRead
  def self.run(&b)
    @blk_f = b
  end
  def self.go
    (@blk_f ||= nil).call
  end
  run { include M }
  go
end

class StoredAndRun
  def self.run(&b)
    (@blk_g = b).call
  end
  run { include M }
end

class ArgUse
  def self.keep(x) = x.call
  def self.run(&b)
    keep(@blk_h = b)
  end
  run { include M }
end

class ShadowBase
  def self.run(base = nil, &b)
    b.call
  end
end

class ShadowedParam < ShadowBase
  def self.run(base = nil, &b)
    @blk_i = b
    [1].each do |base|
      if base.nil?
        @seen = true
      else
        super
      end
    end
  end
  run { include M }
end

class StoreOnly
  def self.run(&b)
    @blk_j = b
  end
  run { include M }
end

class StoreLoc
  def self.run(&b)
    @blk_k = b
    @line = @blk_k.source_location[1]
  end
  def self.line = @line
  run { include M }
end

p StoreOnly.include?(M), StoreLoc.include?(M), StoreLoc.line
