# Methods defined in Object work on builtin instances and builtin classes,
# with and without a block, even after a runtime feature is required.

require "socket"

class Object
  def my_with_opts(tag = :ok)
    [self.class.name, tag, block_given? ? yield(self) : :no_blk]
  end

  def my_present?
    true
  end

  private

  def my_priv_blk
    yield self
  end
end

class SubHash < Hash
end

p({ a: 1 }.my_with_opts { |h| h[:a] })
p([1, 2].my_with_opts { |a| a.length })
p("hi".my_with_opts { |s| s.upcase })
p(42.my_with_opts { |n| n + 1 })
p(:sym.my_with_opts { |s| s.to_s })
p(nil.my_with_opts { |x| x.nil? })
p(true.my_with_opts { |x| x })
p(SubHash.new.my_with_opts { |h| h.size })

p String.my_present?
p Hash.my_present?
p Kernel.my_present?
p BasicObject.my_present?
p String.my_with_opts(:cls) { |c| c.name }
p Hash.my_with_opts(:cls) { |c| c.name }
p Kernel.my_with_opts(:mod) { |m| m.name }

# private Object method still enforces visibility on explicit receiver
begin
  {}.my_priv_blk { 1 }
rescue NoMethodError => e
  p [:priv_err, e.class, e.message.include?("private method")]
end
p({}.send(:my_priv_blk) { |h| h.class.name })

# undef on a builtin class or on Class hides the Object method
class Object
  def my_undef_target
    block_given? ? yield : :plain
  end
end

class Hash
  undef_method :my_undef_target
end

begin
  {}.my_undef_target { 1 }
rescue NoMethodError => e
  p [:hash_undef_blk, e.class]
end

class Class
  undef_method :my_undef_target
end

begin
  String.my_undef_target
rescue NoMethodError => e
  p [:cls_undef_plain, e.class]
end

begin
  String.my_undef_target { 1 }
rescue NoMethodError => e
  p [:cls_undef_blk, e.class]
end

class WithMM
  def self.method_missing(m, *a, &b)
    [:mm, m, b ? b.call : nil]
  end
end

p WithMM.my_undef_target { 99 }
p WithMM.my_undef_target
