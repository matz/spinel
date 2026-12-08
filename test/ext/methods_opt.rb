# --ext-class fixture: methods with optional and rest parameters, which a
# host calls by name with each count of arguments they take
# (methods_opt_host.c): a method the named class inherits, a singleton
# method, a method the named class defines again with fixed parameters, a
# method made private after its def, and a method with a keyword
# parameter, which a call with no keyword runs with its default
# (methods_kw.rb has the calls with keywords). A module that the named class
# includes, and a module that module includes, are not in the list: their
# methods with an optional parameter have their rows too. So have the
# methods of a module that the top level mixes in with the class as the
# receiver (Extra). Alt::Deep and Deep have one leaf name and Alt::Deep
# includes Deep: the search for the classes that include them ends.
# methods_blk.rb has the methods with a block.
module ExtOpt
  module Deep
    def deep(n = 1)
      "deep #{n}"
    end
  end

  module Alt
    module Deep
      include ExtOpt::Deep

      def alt(n = 1)
        "alt #{n}"
      end
    end
  end

  module Extra
    def extra(n = 5)
      "extra #{n}"
    end
  end

  module Tags
    include Deep

    def tag(t = 7, u = 8)
      "tag #{t} #{u}"
    end
  end

  class Pt
    def initialize(x, y)
      @x = x
      @y = y
    end

    def sum
      @x + @y
    end
  end

  class Base
    def initialize
      @log = []
    end

    def where(cond = nil, *args)
      @log << "where(#{cond.inspect}, #{args.size})"
      self
    end

    def self.pick(a, b = 2)
      a + b
    end

    def self.sym(a, k = :x)
      "#{a} #{k}"
    end

    def self.vt(a, pt = Pt.new(1, 2))
      "#{a} #{pt.sum}"
    end

    def self.opt_int(a, n = 5)
      "#{a} #{n + 1}"
    end

    def self.opt_flt(a, f = 1.5)
      "#{a} #{f * 2}"
    end

    def self.opt_nint(a, n = nil)
      n ? "#{a} #{n + 1}" : "#{a} none"
    end

    def self.opt_nflt(a, f = nil)
      f ? "#{a} #{f * 2}" : "#{a} none"
    end

    def self.opt_bool(a, f = false)
      f ? "#{a} yes" : "#{a} no"
    end

    def self.opt_str(a, s = +"d")
      s << "!"
      s
    end

    def self.opt_ia(a, xs = [1, 2])
      "#{a} #{xs.first + xs.last}"
    end

    def self.opt_fa(a, xs = [1.5, 2.5])
      "#{a} #{xs.first * xs.last}"
    end

    def self.opt_sa(a, xs = ["p", "q"])
      "#{a} #{xs.first + xs.last}"
    end

    def self.opt_pa(a, xs = [1, "q"])
      "#{a} #{xs.first} #{xs.size}"
    end

    def self.opt_obj(a, o = Base.new)
      "#{a} #{o.class} #{o.show}"
    end

    def self.mk_base
      Base.new
    end

    # the named class defines it with a fixed parameter: its row is that one
    def lim(n = 1)
      @log << "base lim #{n}"
      self
    end

    def hid(x = 1)
      x
    end
    private :hid

    def show
      @log.join(" ")
    end
  end

  class Rel < Base
    include Tags

    def order(*args)
      @log << "order(#{args.size})"
      self
    end

    def lim(n)
      @log << "lim #{n}"
      self
    end

    def kw(a = 1, k: 2)
      a + k
    end
  end

  #: () -> untyped
  def self.make
    Rel.new
  end
end

ExtOpt::Rel.include(ExtOpt::Extra)

ExtOpt::Base.opt_nint(1, 4)
ExtOpt::Base.opt_nflt(1, 2.5)
