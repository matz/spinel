# An autoload for a feature that a require provided already calls no
# Kernel#require hook; a fresh feature calls it once.
require "tmpdir"

$ev = []
module Kernel
  alias_method :apnh_orig_require, :require
  def require(f)
    $ev << File.basename(f.to_s)
    apnh_orig_require(f)
  end
  private :require
end

Dir.mktmpdir do |dir|
  real = File.realpath(dir)
  File.write("#{real}/present.rb", "Present = 1\n")
  File.write("#{real}/fresh.rb", "module Fresh; end\n")
  require "#{real}/present.rb"
  $ev.clear
  Object.autoload(:Missing, "#{real}/present.rb")
  p((Missing rescue $!.class))
  p $ev
  Object.autoload(:Missing2, "#{real}/present")
  p((Missing2 rescue $!.class))
  p $ev
  Object.autoload(:Fresh, "#{real}/fresh.rb")
  p Fresh.class, $ev
end
