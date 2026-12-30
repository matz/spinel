module Web
  class Driver
    autoload :Client, File.expand_path("../autoload_computed_order", __FILE__) + "/client"
    autoload :Hybi, File.expand_path("../autoload_computed_order", __FILE__) + "/hybi"
    autoload :Server, File.expand_path("../autoload_computed_order", __FILE__) + "/server"

    def self.make = Client.new
    def self.serve = Server.new
    def close = "driver"
  end
end
p Web::Driver.make.go, Web::Driver.serve.close, Web::Driver.serve.go
