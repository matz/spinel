class Writer
  def token=(value)
    @token = value
  end
  private :token=
  attr :token
  alias_method :with_reader, :token= if ARGV.empty?
  attr(*[:token])
  remove_method :token
  alias_method :without_reader, :token= if ARGV.empty?
end

p Writer.private_method_defined?(:with_reader)
p Writer.private_method_defined?(:without_reader)
