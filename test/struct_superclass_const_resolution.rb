# Constant lookup for Struct subclass makers (`K.new(...)`):
# lexical enclosing scopes precede ancestors of the innermost class or module,
# top-level constants come last, and leading `::` paths bypass lexical scopes.

class Opts < Struct; end

class Base
  class Opts < Struct.new(:z)
    def hi = "z=#{z}"
  end
end

module Other
  class Opts < Struct; end
end

class Sub < Base
  W = Opts.new(:a)
  def self.show = [W.class.to_s, W.hi, W.z]
end

p Sub.show
p Sub::W

class Maker < Struct.new(:z)
  def hi = "top:#{z}"
end

class MakerBase
  class Maker < Struct
    def self.tag = :maker_base
  end
end

class MakerSub < MakerBase
  class Child < Maker.new(:v)
    def show = [self.class.tag, v]
  end
end

p [MakerSub::Child.new(9).show, MakerSub::Child < MakerBase::Maker]

module LexicalOuter
  class Opts < Struct.new(:z)
    def hi = "lexical:#{z}"
  end

  class LexBase
    class Opts < Struct; end
  end

  class LexSub < LexBase
    W = Opts.new(:b)
    def self.show = [W.class.to_s, W.hi]
  end
end

p LexicalOuter::LexSub.show

class OuterHolder < Base
  class Nested
    class FromTop < Opts.new(:v); end
  end
end

p [OuterHolder::Nested::FromTop.new(5).v, OuterHolder::Nested::FromTop < ::Opts]

module MixOpts
  class Opts < Struct.new(:z)
    def hi = "mix:#{z}"
  end
end

class MixSub
  include MixOpts
  W = Opts.new(:m)
  def self.show = [W.class.to_s, W.hi]
end

p MixSub.show

module Root
  class Opt < Struct
    def self.from = :root
  end
end

module Outer
  module Root
    class Opt < Struct.new(:a)
      def hi = "outer:#{a}"
    end
  end

  class Absolute < ::Root::Opt.new(:value); end
  REL = Root::Opt.new(:r)
end

p [Outer::Absolute.new(4).value, Outer::Absolute.from, Outer::Absolute < ::Root::Opt]
p [Outer::REL.class.to_s, Outer::REL.hi]

module AbsConcrete
  class Opt < Struct.new(:a)
    def hi = "abs_concrete:#{a}"
  end
end

module OuterAbs
  module AbsConcrete
    class Opt < Struct
      def self.from = :outer_abs
    end
  end

  ABS = ::AbsConcrete::Opt.new(:x)
  class RelSub < AbsConcrete::Opt.new(:v); end
end

p [OuterAbs::ABS.class.to_s, OuterAbs::ABS.hi]
p [OuterAbs::RelSub.new(11).v, OuterAbs::RelSub.from, OuterAbs::RelSub < OuterAbs::AbsConcrete::Opt]

module OuterHdr
  module HdrRoot
    class Opt < Struct.new(:a); end
  end

  module ::HdrRoot
    class Opt < Struct
      def self.from = :hdr_root
    end
  end

  class FromHdr < ::HdrRoot::Opt.new(:k); end
end

p [OuterHdr::FromHdr.new(12).k, OuterHdr::FromHdr.from]

# A nearer module or value constant shadows an outer Struct subclass.
class ModBase
  module Opts
    def self.new(x) = [:from_mod, x]
  end
end

class ModSub < ModBase
  W = Opts.new(:a)
end

p ModSub::W

module LexModOuter
  module Opts
    def self.new(x) = [:lex_mod, x]
  end
  W = Opts.new(:a)
end

p LexModOuter::W

class Factory
  def new(x) = [:factory, x]
end

class ValBase
  Opts = Factory.new
end

class ValSub < ValBase
  W = Opts.new(:a)
end

p ValSub::W

class PathBase; end
PathBase::Opts = Factory.new

class PathSub < PathBase
  W = Opts.new(:p)
end

p PathSub::W
