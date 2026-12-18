class Service; end
begin
  class << Service
    if !ARGV.empty?
      def m = 1
    end
    undef m, other
  end
rescue NameError => e
  p e.receiver.equal?(Service), e.name
end
