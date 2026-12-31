# Regression tests for unified visibility resolution:
# 1. Builtin ancestor overrides ahead of Object (Numeric#dup, String#dup) stay public
#    when Object makes :dup private, while user classes (Plain) still raise.
# 2. Temporal Kernel private -> call (raises) -> Object public -> call (succeeds).
# 3. FalseClass reopening `public` is respected on TY_BOOL receivers.
# 4. Protected top-level def stays protected when called from a BasicObject subclass
#    (even when BasicObject itself is not reopened), while remaining open to Object subclasses.
# 5. Protected IO methods: accessible from IO-family subclass (File < IO) and same class (File),
#    rejected when parent (IO) calls subclass (File) protected method on an IO receiver,
#    and rejected from unrelated classes.

def try_call
  yield
rescue NoMethodError => e
  [:nme, e.name]
end

# 1. Numeric#dup / String#dup stay public when Object makes :dup private; Plain.new.dup raises
# A rescue makes the body partial. Only the first word is reached.
begin
  class Object
    private :dup
  end
  raise NameError
  class Object
    private :freeze
  end
rescue NameError
end
class Plain; end
p [:skipped_word, try_call { Plain.new.freeze.frozen? }]
p [:int_dup, 1.dup]
p [:flt_dup, 1.5.dup]
p [:str_dup, "hi".dup]
p [:plain_dup, try_call { Plain.new.dup }]

# 2. Temporal load order: Kernel private closes before Object public opens
module Kernel
  private :itself
end
# An unplaced word on String cannot open Integer's lookup chain.
edit_string = -> { class String; private :itself; end; nil }
begin
  p [:before_obj_open_int, 42.itself]
rescue NoMethodError => e
  p [:before_obj_open_int, e.name, e.receiver]
end
begin
  Plain.new.itself
  p [:before_obj_open, :unexpected]
rescue NoMethodError => e
  p [:before_obj_open, :nme, e.name]
end
class Object
  public :itself
end
p [:after_obj_open_int, 42.itself]
p [:after_obj_open_plain, Plain.new.itself.class]

# 3. FalseClass reopening opens a root-closed method on TY_BOOL
class Object
  private :frozen?
end
class FalseClass
  public :frozen?
end
p [:false_frozen, false.frozen?]
p [:true_frozen, try_call { true.frozen? }]
def probe_frozen(value)
  value.frozen?
rescue NoMethodError => e
  [e.name, e.receiver]
end
p [:bool_frozen, probe_frozen(true), probe_frozen(false)]
p [:plain_frozen, try_call { Plain.new.frozen? }]

# 4. Protected top-level def called from BasicObject subclass vs Object subclass
def top_prot
  :secret_top
end
class Object
  protected :top_prot
end
class BlankCaller < BasicObject
  def call_other(x)
    x.top_prot
  end
end
class ObjCaller
  def call_other(x)
    x.top_prot
  end
end
p [:blank_prot, try_call { BlankCaller.new.call_other(Plain.new) }]
p [:obj_prot, ObjCaller.new.call_other(Plain.new)]

# 5. Protected IO methods across IO/File hierarchy and unrelated caller
class IO
  protected def io_secret
    :io_ok
  end
  def call_file_secret(other)
    other.file_secret
  end
end
class File < IO
  protected def file_secret
    :file_ok
  end
  def read_other_secret(other)
    other.io_secret
  end
  def read_other_file_secret(other)
    other.file_secret
  end
end
class UnrelatedIO
  def read_other_secret(other)
    other.io_secret
  end
end
f = File.open("/dev/null")
p [:file_io_prot, f.read_other_secret(STDOUT)]
p [:io_calls_file_prot, try_call { STDOUT.call_file_secret(f) }]
p [:file_calls_file_prot, f.read_other_file_secret(f)]
f.close
p [:io_unrel, try_call { UnrelatedIO.new.read_other_secret(STDOUT) }]

# 6. Unplaced visibility word on Object stays visible to bare public_send
open_sprintf = -> { class Object; public :sprintf; end; nil }
open_sprintf.call
p [:unplaced_pub_send, public_send(:sprintf, "%d", 7)]
