class Reader
  protected def read = 1
  public :read
  private [:read]
  alias_method :hidden, :read if ARGV.empty?
  if ARGV.empty?
    public :read
    alias visible read
  end

  def old = 1
  private :old
  def old = 2
  alias fresh old if ARGV.empty?
  protected :old
  alias kept old if ARGV.empty?

  public def initialize
  end
  alias reset initialize if ARGV.empty?
end

p Reader.private_method_defined?(:hidden)
p Reader.public_method_defined?(:visible)
p Reader.public_method_defined?(:fresh)
p (Reader.new.fresh rescue :missing)
p Reader.protected_method_defined?(:kept)
p Reader.public_method_defined?(:reset)
p (Reader.new.visible rescue :hidden)

class Direct
  private def read = 9
  public :read
  alias saved read if ARGV.empty?
end
p (Direct.new.saved rescue :hidden)

class Branch
  private def take = 1
  public :take
  private :take if ARGV.empty?
  alias retained take if ARGV.empty?
end
p Branch.private_method_defined?(:retained)
p (Reader.new.send(:kept) rescue :missing)

class Edits
  protected def secret = 1
  public :secret
  self.private :secret
  alias sealed secret if ARGV.empty?
  def read = 2
  if ARGV.empty?
    begin
      (private :read)
    end
    alias held read
  end
  def token = 4
  private(*([:token]))
  public(*nil)
  alias copied token if ARGV.empty?
  def mixed = 5
  private(:token, *nil, *[:mixed])
  alias_method :combined, :mixed if ARGV.empty?
  def name = 3
  private :name unless ARGV.empty?
  alias available name if ARGV.empty?
end
p Edits.private_method_defined?(:sealed)
p Edits.private_method_defined?(:held)
p Edits.private_method_defined?(:copied)
p Edits.private_method_defined?(:combined)
p Edits.public_method_defined?(:available)

module Namespace
  class Example
    begin
      def read = 1
      private :read
      alias enclosed read if ARGV.empty?
    end
  end
end

p Namespace::Example.private_method_defined?(:enclosed)

class DirectPrivate
  def read = 7
  private :read
  alias direct_private read if ARGV.empty?
end

p (DirectPrivate.new.direct_private rescue :hidden)
p (DirectPrivate.new.send(:direct_private) rescue :missing)

class Guarded
  protected def guarded_source = 1
  public :guarded_source
  if (private(:guarded_source); ARGV.empty?)
    alias via_guard guarded_source
  end
  alias after_guard guarded_source if ARGV.empty?
end
p Guarded.private_method_defined?(:via_guard)
p Guarded.private_method_defined?(:after_guard)

class Sent
  private def sent_source = 1
  public :sent_source
  send(:private, :sent_source)
  alias_method :via_send, :sent_source if ARGV.empty?
end
p Sent.private_method_defined?(:via_send)

class CaseEdit
  private def read = 1
  public :read
  case (private(:read); ARGV.empty?)
  when true
    alias via_case read
  end
end
p CaseEdit.private_method_defined?(:via_case)

class LoopEdit
  private def read = 1
  public :read
  i = 0
  while i < 2
    alias via_loop read if i == 1
    private :read
    i += 1
  end
end
p LoopEdit.private_method_defined?(:via_loop)

class Normalized
  protected def read = 1
  public :read
  send(:private, [:read])
  alias via_array read if ARGV.empty?
end

p Normalized.private_method_defined?(:via_array)

module Marker
end

class AfterBegin
  begin
    include Marker
    def versioned = 1
    private :versioned
    def versioned = 2
    def inner = 2
    private :inner
    def read = 1
  end
  private :read
  alias latest versioned if ARGV.empty?
  alias via_begin read if ARGV.empty?
  alias inside inner if ARGV.empty?
end

p AfterBegin.private_method_defined?(:via_begin)
p (AfterBegin.new.via_begin rescue :hidden)
p AfterBegin.private_method_defined?(:inside)
p (AfterBegin.new.inside rescue :hidden)
p AfterBegin.public_method_defined?(:latest)
p (AfterBegin.new.latest rescue :missing)

class WithBlock
  def read = :alias_method
  private(:read) {}
  alias via_block read if ARGV.empty?
end

p WithBlock.private_method_defined?(:via_block)
p (WithBlock.new.via_block rescue :hidden)

class Rewritten
  private def read = 1
  public :read
  (private def read = 1)
  alias duplicate read if ARGV.empty?
end
p Rewritten.private_method_defined?(:duplicate)

class Rescued
  private def read = 1
  public :read
  begin
    private :read
  rescue NameError
    nil
  else
    alias via_rescue read if ARGV.empty?
  end
end

p Rescued.private_method_defined?(:via_rescue)

class OtherSide
  def read = 1
  private :read
  def self.read = 2
  alias via_instance read if ARGV.empty?
end

p OtherSide.private_method_defined?(:via_instance)

class Earlier
  def picked_now = 1
  alias original picked_now

  def read = 2
  private :read
  alias picked_now read if ARGV.empty?
end

p Earlier.new.original
p Earlier.private_method_defined?(:picked_now)
p (Earlier.new.picked_now rescue :hidden)

class ClassWord
  def read = 1
  private :read
  public def self.read = 2
  alias class_word read if ARGV.empty?
end

p (ClassWord.new.class_word rescue :missing)

class Opposite
  def candidate = 1
  def read = 2
  private :read

  if ARGV.empty?
    alias candidate read
  else
    alias backup candidate
  end
end

p Opposite.private_method_defined?(:candidate)
p (Opposite.new.candidate rescue :hidden)
