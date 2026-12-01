# dup calls a program's initialize_dup and clone its initialize_clone, whose
# super reaches Object's, which calls initialize_copy, as CRuby does.
class Doc
  attr_reader :log
  def initialize = @log = ["new"]
  def initialize_dup(other)
    super
    @log = ["dup"]
  end
  def initialize_clone(other, freeze: nil)
    super
    @log = ["clone"]
  end
end
p Doc.new.dup.log
p Doc.new.clone.log
class Note
  attr_reader :log
  def initialize = @log = []
  def initialize_copy(o) = @log = @log + ["copy"]
  def initialize_dup(o)
    super(o)
    @log += ["dup"]
  end
end
p Note.new.dup.log
p Note.new.clone.log
class Plain
  attr_accessor :v
  def initialize_copy(o) = @v = :copied
end
p Plain.new.dup.v
