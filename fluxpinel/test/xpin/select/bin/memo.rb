# A program whose compiled class runs the block of a file that the
# interpreter runs (plugins/memo.rb) on its object. The block sets
# instance variables that the compiled class does not name.
class Request
  attr_reader :path

  def initialize(path)
    @path = path
    @status = 200
  end

  def status = @status

  def self.run(path, &block) = new(path).instance_exec(&block)
end

p Request.new("/").status

load File.join(__dir__, "../plugins", "#{ARGV[0] || "memo"}.rb")
