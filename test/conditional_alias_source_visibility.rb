class Recorder
  def one = 1
  def two = 2
  private :one, :two
  alias saved one if ARGV.send(:empty?)
  alias skipped one unless ARGV.empty?
  alias guarded one unless ARGV.public_send(:include?, "one")
  alias_method :copied, :two if ARGV.empty?
  public :one, :two
  alias exposed one if ARGV.empty?
  protected :two
  alias limited two if ARGV.empty?
end

r = Recorder.new
p Recorder.private_method_defined?(:saved)
p Recorder.private_method_defined?(:guarded)
p Recorder.private_method_defined?(:copied)
p Recorder.protected_method_defined?(:limited)
p Recorder.public_method_defined?(:exposed)
p r.respond_to?(:saved), r.respond_to?(:saved, true)
p (r.saved rescue :hidden), (r.send(:copied) rescue :missing)
p Recorder.private_method_defined?(:skipped), r.respond_to?(:skipped, true)
