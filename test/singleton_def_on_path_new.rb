# def obj.m, class << obj and obj.extend where obj is made by `Outer::K.new`
module Outer
  class Doc
    attr_reader :log

    def initialize(name = "doc")
      @log = [name]
    end

    def error(msg) = @log << "quiet #{msg}"

    def run
      error("x")
      log
    end
  end

  module Deep
    class Doc
      def error(msg) = "deep #{msg}"
      def run = error("y")
    end
  end
end

module Loud
  def error(msg) = super("LOUD #{msg}")
end

def run_it(doc) = doc.run

def by_def
  d = Outer::Doc.new("a")
  def d.error(msg) = @log << "own #{msg}"
  p run_it(d)
  p d.class, d.instance_of?(Outer::Doc), d.singleton_methods
end

def by_class
  d = ::Outer::Deep::Doc.new
  class << d
    def error(msg)
      raise "parse #{msg}"
    end
  end
  begin
    d.run
  rescue => e
    p e.message
  end
  p d.class
end

by_def
by_class

e = Outer::Doc.new
e.extend(Loud)
p e.run
p Outer::Doc.new("plain").run
p Outer::Deep::Doc.new.run
