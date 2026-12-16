# The class-body macro form declines: a block the call passes on, which runs
# with the class as self, changes an object a local of the macro shares with
# an instance variable of the class, which a guard reads after it.
class C
  def self.param(name, &block)
    opts = []
    @saved = opts
    @saved = @saved
    [1].each(&block)
    attr_reader name if opts.empty?
  end
  param(:x) { @saved << :a }
end
p C.method_defined?(:x)
