class Web::Driver
  class Server < Web::Driver
    %w[go close].each do |method|
      define_method(method) do |*args, &block|
        @delegate ||= Hybi.new
        @delegate.__send__(method, *args, &block)
      end
    end
  end
end
