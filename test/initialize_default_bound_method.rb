class Client
  def initialize(token:, transport: method(:post_json))
    @token = token
    @transport = transport
  end

  def send_request = @transport.call("body")

  private

  def post_json(body) = [@token, body]
end

p Client.new(token: "token").send_request
