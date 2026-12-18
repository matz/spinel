# A module prepended to Kernel can intercept autoload via require and
# delegate to the builtin Kernel#require through super.
require "tmpdir"

MAIN_OBJ = self
$prep_log = []

Kernel.prepend(Module.new do
  def require(path)
    $prep_log << [self.equal?(MAIN_OBJ), File.basename(path)]
    super(path)
  end
end)

Dir.mktmpdir do |dir|
  f = "#{File.realpath(dir)}/prepended.rb"
  File.write(f, "module AutoPrepended; V = 42; end\n")
  Object.autoload(:AutoPrepended, f)
  p [AutoPrepended::V, $prep_log]
end
