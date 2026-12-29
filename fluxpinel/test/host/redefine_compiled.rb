# A script that defines a compiled method again: compiled code calls the
# method directly, so the definition is an error (docs/design.md, section
# 5.1). CRuby takes each one, so the answer is in the .expected file.

module FxKernel
  def self.tried
    yield
    puts "defined"
  rescue NotImplementedError => e
    puts e.message
  end

  tried { class Report; def head = 1; end }
  tried { class Report; def body = 1; end }
  tried { class Report; def foot = 1; end }
  tried { class Report; def initialize = @pages = 1; end }
  tried { class Report; def pages = 1; end }
  # the methods of a superclass and of a module
  tried { class Report; def title = 1; end }
  tried { class Report; def date = 1; end }
  tried { module Dated; def date = 1; end }
  # the class side
  tried { class Report; def self.size = 1; end }
  tried { def Paper.size = 1 }
  tried { class << Paper; def size = 1; end }
  tried { Paper.define_singleton_method(:size) { 1 } }
  tried { Paper.instance_eval { def size = 1 } }
  # define_method, with a block and with a method
  tried { Report.define_method(:head) { 1 } }
  tried { Report.define_method(:head, Paper.instance_method(:title)) }
  tried { Report.class_eval { def head = 1 } }
  tried { Report.class_eval("def head = 1") }
  tried { Report.class_eval { define_method(:body) { 1 } } }
  tried { Fluxpinel.eval("class FxKernel::Report; def head = 1; end") }

  # a method from a builtin class
  tried { class Report; def to_s = "s"; end }
  tried { class Report; def ==(o) = true; end }
  tried { class Report; def method_missing(n, *) = n; end }
  tried { def Report.name = "n" }
  tried { def Report.new(*) = nil }
  # attr_*, alias, undef and remove_method
  tried { class Report; attr_accessor :pages; end }
  tried { class Report; attr_reader :title; end }
  tried { class Report; alias head title; end }
  tried { class Report; alias_method :date, :title; end }
  tried { class Report; undef title; end }
  tried { class Report; undef_method :to_s; end }
  tried { class Report; remove_method :head; end }
  tried { class << Paper; undef size; end }
  # a method of one object
  r = Report.new(1)
  tried { def r.head = 1 }
  tried { r.define_singleton_method(:to_s) { "s" } }
  tried { class << r; attr_reader :title; end }
  tried { r.instance_eval { def body = 1 } }
  # a module of the script, in front of the methods and behind them
  module Front
    def head = 1
    def added = "added"
  end
  module Behind
    def title = 1
  end
  tried { class Report; prepend Front; end }
  tried { class Report; include Behind; end }
  tried { class Report; include Comparable; end }
  tried { r.extend(Front) }
  tried { Report.extend(Module.new { def size = 1 }) }
  # a module that the class has already
  module Later
  end
  tried { class Report; prepend Later; end }
  tried { module Later; def head = 1; end }
  tried { module Later; def late = "late"; end }
  tried { module Dated; def title = 1; end }
  tried { module Dated; def to_s = 1; end }

  # nothing changed
  p head(Report.new(3)), Report.new(3).head

  # a new name, twice, and an own class under a compiled one
  tried { class Report; def tail = "tail"; end }
  tried { class Report; def tail = [super_tail, pages]; def super_tail = "tail2"; end }
  p Report.new(5).tail
  tried { class Paper; def self.made = "made"; end }
  p Paper.made, Report.made
  p r.late

  # the forms that change no compiled method
  module Behind2
    def head = 1   # Report#head stays in front of it
    def more = "more"
  end
  tried { class Report; include Behind2; attr_accessor :note; alias other head; end }
  tried { class Report; undef tail; remove_method :super_tail; end }
  tried { r.extend(Module.new { def single = "single" }) }
  tried { def r.own = note }
  tried { def Report.inherited(k) = puts("under Report: #{k}") }
  r.note = 7
  p r.head, r.other, r.more, r.single, r.own, r.respond_to?(:tail)
end

# a top-level method with a name of a compiled class
FxKernel.tried { eval("def title = 1", TOPLEVEL_BINDING) }

class Letter < FxKernel::Report
  def initialize(n) = super
  def title = "letter"
  def self.size = 5
  define_method(:date) { "tomorrow" }
end
p [Letter.instance_method(:title).owner, Letter.size]
class Letter
  def title = "letter2"
end
p Letter.instance_methods(false).sort
