module HTTP2
  class Client < Connection
    def initialize(settings = {})
      super
    end
    def send_frame(frame)
      puts "Client#send_frame"
      super
    end
    def send_connection_preface
    end
    def verify_peer_stream(id)
    end
  end
end
