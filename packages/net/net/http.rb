# Spinel bundled `net/http` -- an HTTP/HTTPS client.
#
# The spelling is CRuby's, so a program written against it compiles here:
#
#     Net::HTTP.get(URI("https://example.com/"))
#     res = Net::HTTP.get_response(URI("https://example.com/"))
#     Net::HTTP.start(host, 443, use_ssl: true) { |http| http.request(req) }
#
# Pure Ruby over TCPSocket and the openssl package: nothing here speaks TLS,
# it asks OpenSSL::SSL::SSLSocket for a connection and then reads and writes
# lines. Which also means an https request needs the openssl package, and says
# so if it is missing rather than failing somewhere lower down.
#
# What is absent is absent the way a subset is, and a program naming it fails
# to compile rather than at run time:
#
# * HTTP/1.1. The requests of one `start` session share its connection while
#   both sides keep it alive (keep_alive_timeout, max_retries); a request
#   with no session asks for `Connection: close`. There is no pipelining, no
#   connection pool shared between sessions and no HTTP/2
# * a proxy is spoken to in plain http (Net::HTTP.Proxy, the p_addr
#   arguments, or http_proxy and no_proxy in the environment); an https
#   request goes through it in a CONNECT tunnel
# * no cookie jar, no automatic redirect following (#get_response hands
#   back the 3xx and its Location, as CRuby's does)
# * a gzip or deflate body is inflated whole once it is read; not streamed
require "socket"
require "timeout"
require "net/protocol"
require "uri"
require "zlib"

module Net
  # The part of CRuby's protocol error tree the HTTP errors sit under, so a
  # `rescue Net::ProtocolError` catches what it catches there.
  class ProtocolError < StandardError; end
  class ProtoFatalError < ProtocolError; end
  class ProtoServerError < ProtocolError; end
  class ProtoRetriableError < ProtocolError; end

  # A status line or a header line that is not one, as CRuby raises them.
  # Neither is a ProtocolError there, so a `rescue Net::ProtocolError` does
  # not catch them here either.
  class HTTPBadResponse < StandardError; end
  class HTTPHeaderSyntaxError < StandardError; end

  # The response an HTTP error came from, as CRuby carries it. The package
  # also raises HTTPError itself with a message alone (no status line at
  # all), so the response is optional here.
  module HTTPExceptions
    def initialize(msg, res = nil)
      super(msg)
      @response = res
    end

    attr_reader :response
  end

  class HTTPError < ProtocolError
    include HTTPExceptions
  end

  class HTTPRetriableError < ProtoRetriableError
    include HTTPExceptions
  end

  class HTTPClientException < ProtoServerError
    include HTTPExceptions
  end

  class HTTPFatalError < ProtoFatalError
    include HTTPExceptions
  end

  # Raised when the peer accepts the connection and then says nothing for
  # read_timeout seconds, when it stops taking the request for
  # write_timeout seconds, and when a connection cannot be established
  # within open_timeout. Same classes and same base as CRuby's:
  # Timeout::Error, so `rescue Timeout::Error` catches any of them, which is
  # what a caller with a deadline writes.
  class ReadTimeout < Timeout::Error
    def message = "Net::ReadTimeout"
  end

  class WriteTimeout < Timeout::Error
    def message = "Net::WriteTimeout"
  end

  class OpenTimeout < Timeout::Error
    def message = "Net::OpenTimeout"
  end

  # CRuby's Net::HTTPHeader, the header half of a request and a response:
  # one Hash of the downcased name => the values in the order they were set,
  # which every reader goes through, so a lookup is case-insensitive and a
  # header cannot be held twice under two spellings. HTTPGenericRequest and
  # HTTPResponse include it, and so may a program's own class, after
  # `initialize_http_header`. The wire spelling is the capitalized name
  # (each_capitalized), as CRuby's request writes it.
  module HTTPHeader
    MAX_KEY_LENGTH = 1024
    MAX_FIELD_LENGTH = 65536

    def initialize_http_header(initheader)
      @header = {}
      return unless initheader
      initheader.each do |key, value|
        next if value.nil?
        value = value.strip
        if key.to_s.bytesize > MAX_KEY_LENGTH
          raise ArgumentError, "too long (#{key.bytesize} bytes) header: #{key[0, 30].inspect}..."
        end
        if value.to_s.bytesize > MAX_FIELD_LENGTH
          raise ArgumentError, "header #{key} has too long field value: #{value.bytesize}"
        end
        if value.count("\r\n") > 0
          raise ArgumentError, "header #{key} has field value #{value.inspect}, this cannot include CR/LF"
        end
        @header[key.downcase.to_s] = [value]
      end
    end

    def size
      @header.size
    end

    alias length size

    # The values joined by ", ", or nil.
    def [](key)
      a = @header[key.downcase.to_s]
      a.nil? ? nil : a.join(", ")
    end

    # Sets the header to the value (each element of an Enumerable one
    # value); nil removes it.
    def []=(key, val)
      unless val
        @header.delete(key.downcase.to_s)
        return val
      end
      __set_field(key, val)
    end

    # Adds a value after the ones the header holds, or sets it.
    def add_field(key, val)
      k = key.downcase.to_s
      if @header.key?(k)
        __append_field_value(@header[k], val)
      else
        __set_field(key, val)
      end
    end

    def __set_field(key, val)
      if Enumerable === val
        ary = []
        __append_field_value(ary, val)
        @header[key.downcase.to_s] = ary
      else
        val = val.to_s
        raise ArgumentError, "header field value cannot include CR/LF" if val.b.count("\r\n") > 0
        @header[key.downcase.to_s] = [val]
      end
    end

    def __append_field_value(ary, val)
      if Enumerable === val
        val.each { |x| __append_field_value(ary, x) }
      else
        val = val.to_s
        raise ArgumentError, "header field value cannot include CR/LF" if /[\r\n]/n.match?(val.b)
        ary.push(val)
      end
    end

    # Each value of the header, a new Array, or nil.
    def get_fields(key)
      a = @header[key.downcase.to_s]
      a.nil? ? nil : a.dup
    end

    # The joined value; for an absent header the block's answer for the
    # downcased name, else the default, else KeyError, as Hash#fetch.
    def fetch(key, *args)
      k = key.downcase.to_s
      a = @header[k]
      return a.join(", ") unless a.nil?
      return yield(k) if block_given?
      return args[0] unless args.empty?
      raise KeyError, "key not found: #{k.inspect}"
    end

    # Without a block, each of the walks below answers an Enumerator.
    def each_header
      return enum_for(:each_header) unless block_given?
      @header.each { |k, va| yield k, va.join(", ") }
    end

    alias each each_header

    def each_name
      return enum_for(:each_name) unless block_given?
      @header.each_key { |k| yield k }
    end

    alias each_key each_name

    def each_capitalized_name
      return enum_for(:each_capitalized_name) unless block_given?
      @header.each_key { |k| yield __capitalize(k) }
    end

    def each_value
      return enum_for(:each_value) unless block_given?
      @header.each_value { |va| yield va.join(", ") }
    end

    # Removes the header and answers the values it held.
    def delete(key)
      @header.delete(key.downcase.to_s)
    end

    def key?(key)
      @header.key?(key.downcase.to_s)
    end

    def to_hash
      @header.dup
    end

    def each_capitalized
      return enum_for(:each_capitalized) unless block_given?
      @header.each { |k, v| yield __capitalize(k), v.join(", ") }
    end

    alias canonical_each each_capitalized

    def __capitalize(name)
      name.to_s.split("-").map { |s| s.capitalize }.join("-")
    end

    # The byte ranges of a Range header, as Ranges (-1 for an open end).
    def range
      return nil unless @header["range"]
      value = self["Range"]
      m = /\Abytes=((?:,[ \t]*)*(?:\d+-\d*|-\d+)(?:[ \t]*,(?:[ \t]*\d+-\d*|-\d+)?)*)\z/.match(value)
      raise HTTPHeaderSyntaxError, "invalid syntax for byte-ranges-specifier: '#{value}'" if m.nil?
      result = m[1].split(/,/).map do |spec|
        sm = /(\d+)?\s*-\s*(\d+)?/i.match(spec)
        raise HTTPHeaderSyntaxError, "invalid byte-range-spec: '#{spec}'" if sm.nil?
        d1 = sm[1].to_i
        d2 = sm[2].to_i
        if sm[1] && sm[2]
          raise HTTPHeaderSyntaxError, "last-byte-pos MUST greater than or equal to first-byte-pos but '#{spec}'" if d1 > d2
          d1..d2
        elsif sm[1]
          d1..-1
        elsif sm[2]
          -d2..-1
        else
          raise HTTPHeaderSyntaxError, "range is not specified"
        end
      end
      if result.size == 1 && result[0].begin == 0 && result[0].end == -1
        raise HTTPHeaderSyntaxError, "only one suffix-byte-range-spec with zero suffix-length"
      end
      result
    end

    # Sets the Range header from a Range, a length (a negative one counts
    # from the end) or a start and a length; nil removes it.
    def set_range(r, e = nil)
      unless r
        @header.delete("range")
        return r
      end
      if r.is_a?(Range)
        rangestr = __range_spec(r)
      elsif r.is_a?(Numeric)
        # a start and a length, or a length alone
        if e
          rr = (r...r + e)
          @header["range"] = ["bytes=#{__range_spec(rr)}"]
          return rr
        end
        n = r.to_i
        rangestr = (n > 0 ? "0-#{n - 1}" : "-#{-n}")
      else
        raise TypeError, "Range/Integer is required"
      end
      @header["range"] = ["bytes=#{rangestr}"]
      r
    end

    def __range_spec(r)
      first = r.first
      last = r.end
      last -= 1 if r.exclude_end?
      return (first > 0 ? "#{first}-" : "-#{-first}") if last == -1
      raise HTTPHeaderSyntaxError, "range.first is negative" if first < 0
      raise HTTPHeaderSyntaxError, "range.last is negative" if last < 0
      raise HTTPHeaderSyntaxError, "must be .first < .last" if first > last
      "#{first}-#{last}"
    end

    alias range= set_range

    def content_length
      return nil unless key?("Content-Length")
      len = self["Content-Length"].slice(/\d+/)
      raise HTTPHeaderSyntaxError, "wrong Content-Length format" if len.nil?
      len.to_i
    end

    def content_length=(len)
      unless len
        @header.delete("content-length")
        return nil
      end
      @header["content-length"] = [len.to_i.to_s]
    end

    # Whether Transfer-Encoding names chunked.
    def chunked?
      return false unless @header["transfer-encoding"]
      /(?:\A|[^\-\w])chunked(?![\-\w])/i.match?(self["Transfer-Encoding"])
    end

    def content_range
      return nil unless @header["content-range"]
      m = %r<\A\s*(\w+)\s+(\d+)-(\d+)/(\d+|\*)>.match(self["Content-Range"])
      raise HTTPHeaderSyntaxError, "wrong Content-Range format" if m.nil?
      return nil unless m[1] == "bytes"
      m[2].to_i..m[3].to_i
    end

    def range_length
      r = content_range
      r.nil? ? nil : r.end - r.begin + 1
    end

    # The media type alone: `text/html; charset=utf-8` reads `text/html`.
    def content_type
      main = main_type
      return nil unless main
      sub = sub_type
      sub ? "#{main}/#{sub}" : main
    end

    def main_type
      return nil unless @header["content-type"]
      self["Content-Type"].split(";").first.to_s.split("/")[0].to_s.strip
    end

    def sub_type
      return nil unless @header["content-type"]
      sub = self["Content-Type"].split(";").first.to_s.split("/")[1]
      sub.nil? ? nil : sub.strip
    end

    # The parameters after the media type, by name.
    def type_params
      result = {}
      list = self["Content-Type"].to_s.split(";")
      list.shift
      list.each do |param|
        k, v = param.split("=", 2)
        result[k.strip] = v.strip
      end
      result
    end

    # nil removes the header, as `self["Content-Type"] = nil` does (CRuby's
    # raises NoMethodError on the nil)
    def set_content_type(type, params = {})
      if type.nil?
        @header.delete("content-type")
        return nil
      end
      # through the checked setter: a CR or LF in the type or a parameter
      # would end the header on the wire and start another
      __set_field("Content-Type", type + params.map { |k, v| "; #{k}=#{v}" }.join(""))
    end

    alias content_type= set_content_type

    # The body as an application/x-www-form-urlencoded form of the params.
    def set_form_data(params, sep = "&")
      query = URI.encode_www_form(params)
      query = query.gsub("&", sep) if sep != "&"
      self.body = query
      self.content_type = "application/x-www-form-urlencoded"
    end

    alias form_data= set_form_data

    def basic_auth(account, password)
      @header["authorization"] = [__basic_encode(account, password)]
    end

    def proxy_basic_auth(account, password)
      @header["proxy-authorization"] = [__basic_encode(account, password)]
    end

    def __basic_encode(account, password)
      "Basic " + ["#{account}:#{password}"].pack("m0")
    end

    # Whether Connection (or Proxy-Connection) names close.
    def connection_close?
      __connection_token?(/(?:\A|,)\s*close\s*(?:\z|,)/i)
    end

    # Whether Connection (or Proxy-Connection) names keep-alive.
    def connection_keep_alive?
      __connection_token?(/(?:\A|,)\s*keep-alive\s*(?:\z|,)/i)
    end

    def __connection_token?(token)
      ["connection", "proxy-connection"].each do |name|
        values = @header[name]
        next if values.nil?
        values.each { |v| return true if token.match?(v) }
      end
      false
    end
  end

  # The response. `code` is a String, as CRuby has it ("200", not 200), and
  # its headers are Net::HTTPHeader's.
  #
  # A header the server sent more than once (Set-Cookie is the usual one)
  # reads through #[] as its values joined with ", ", as CRuby's does, and
  # through #get_fields as the separate values. `fields` holds those; a
  # response built without it has one value per header.
  class HTTPResponse
    include HTTPHeader

    attr_reader :http_version, :code, :message

    def self.read_new(sock)
      version, code, message = read_status_line(sock)
      response = response_class(code).new(version, code, message)
      each_response_header(sock) { |key, value| response.add_field(key, value) }
      response
    end

    def self.read_status_line(sock)
      line = sock.readline
      match = /\AHTTP(?:\/(\d+\.\d+))?\s+(\d\d\d)(?:\s+(.*))?\z/in.match(line)
      raise HTTPBadResponse, "wrong status line: #{line.dump}" if match.nil?
      [match[1], match[2], match[3]]
    end

    def self.each_response_header(sock)
      key = value = nil
      loop do
        line = sock.readuntil("\n", true).sub(/\s+\z/, '')
        break if line.empty?
        if (line[0] == " " || line[0] == "\t") && value
          value << " " unless value.empty?
          value << line.strip
        else
          yield key, value if key
          key, value = line.strip.split(/\s*:\s*/, 2)
          raise HTTPBadResponse, "wrong header line format" if value.nil?
        end
      end
      yield key, value if key
    end

    def self.response_class(code)
      case code
      when "100" then return HTTPContinue
      when "101" then return HTTPSwitchProtocol
      when "102" then return HTTPProcessing
      when "103" then return HTTPEarlyHints
      when "200" then return HTTPOK
      when "201" then return HTTPCreated
      when "202" then return HTTPAccepted
      when "203" then return HTTPNonAuthoritativeInformation
      when "204" then return HTTPNoContent
      when "205" then return HTTPResetContent
      when "206" then return HTTPPartialContent
      when "207" then return HTTPMultiStatus
      when "208" then return HTTPAlreadyReported
      when "226" then return HTTPIMUsed
      when "300" then return HTTPMultipleChoices
      when "301" then return HTTPMovedPermanently
      when "302" then return HTTPFound
      when "303" then return HTTPSeeOther
      when "304" then return HTTPNotModified
      when "305" then return HTTPUseProxy
      when "307" then return HTTPTemporaryRedirect
      when "308" then return HTTPPermanentRedirect
      when "400" then return HTTPBadRequest
      when "401" then return HTTPUnauthorized
      when "402" then return HTTPPaymentRequired
      when "403" then return HTTPForbidden
      when "404" then return HTTPNotFound
      when "405" then return HTTPMethodNotAllowed
      when "406" then return HTTPNotAcceptable
      when "407" then return HTTPProxyAuthenticationRequired
      when "408" then return HTTPRequestTimeout
      when "409" then return HTTPConflict
      when "410" then return HTTPGone
      when "411" then return HTTPLengthRequired
      when "412" then return HTTPPreconditionFailed
      when "413" then return HTTPPayloadTooLarge
      when "414" then return HTTPURITooLong
      when "415" then return HTTPUnsupportedMediaType
      when "416" then return HTTPRangeNotSatisfiable
      when "417" then return HTTPExpectationFailed
      when "421" then return HTTPMisdirectedRequest
      when "422" then return HTTPUnprocessableEntity
      when "423" then return HTTPLocked
      when "424" then return HTTPFailedDependency
      when "426" then return HTTPUpgradeRequired
      when "428" then return HTTPPreconditionRequired
      when "429" then return HTTPTooManyRequests
      when "431" then return HTTPRequestHeaderFieldsTooLarge
      when "451" then return HTTPUnavailableForLegalReasons
      when "500" then return HTTPInternalServerError
      when "501" then return HTTPNotImplemented
      when "502" then return HTTPBadGateway
      when "503" then return HTTPServiceUnavailable
      when "504" then return HTTPGatewayTimeout
      when "505" then return HTTPVersionNotSupported
      when "506" then return HTTPVariantAlsoNegotiates
      when "507" then return HTTPInsufficientStorage
      when "508" then return HTTPLoopDetected
      when "510" then return HTTPNotExtended
      when "511" then return HTTPNetworkAuthenticationRequired
      end
      case code[0, 1]
      when "1" then HTTPInformation
      when "2" then HTTPSuccess
      when "3" then HTTPRedirection
      when "4" then HTTPClientError
      when "5" then HTTPServerError
      else HTTPUnknownResponse
      end
    end

    def initialize(http_version, code, message, headers = nil, body = nil, fields = nil)
      @http_version = http_version
      @code = code
      @message = message
      @body = body
      @body_reader = nil
      @body_sock = nil
      @decode_content = false
      @read = false
      @body_unavailable = headers.nil?
      @header = {}
      if fields.nil?
        headers.each { |k, v| @header[k.to_s.downcase] = [v] } unless headers.nil?
      else
        fields.each { |k, v| @header[k] = v }
      end
    end

    # The session (Net::HTTP) the body is read from when it is asked for.
    def __body_from(reader, decode_content)
      @body_reader = reader
      @decode_content = decode_content
      @body_unavailable = reader.nil?
    end

    # CRuby's: the body comes from sock (a Net::BufferedIO) for the length of
    # the block and is read by the end of it. It answers the body, nil when
    # the request's method or the response's class has none.
    def reading_body(sock, reqmethodallowbody)
      @body_sock = reqmethodallowbody && self.class.body_permitted? ? sock : nil
      @body_unavailable = false
      begin
        yield
        body
      ensure
        @body_sock = nil
      end
    end

    # The body off sock, framed as the headers say (CRuby's read_body_0).
    def __read_sock_body(sock, dest)
      if chunked?
        loop do
          line = sock.readline
          hex = line.slice(/[0-9a-fA-F]+/)
          raise HTTPBadResponse, "wrong chunk size line: #{line}" if hex.nil?
          break if hex.hex == 0
          dest << sock.read(hex.hex)
          sock.read(2)
        end
        nil until sock.readline.empty?
      elsif (len = content_length || range_length)
        dest << sock.read(len)
      else
        dest << sock.read_all
      end
    end

    def inspect
      "#<#{self.class} #{@code} #{@message} readbody=#{@read}>"
    end

    def body
      read_body
    end

    def read_body(dest = nil, &block)
      if @read
        raise IOError, "#{self.class}#read_body called twice" if dest || block
        return @body
      end
      raise ArgumentError, "both arg and block given for HTTP method" if dest && block
      raise IOError, "attempt to read body out of block" if @body_unavailable
      if !@body_sock.nil?
        out = block.nil? ? (dest || String.new) : ReadAdapter.new(block)
        __read_sock_body(@body_sock, out)
        @body = out
      elsif !@body_reader.nil? || (!@body.nil? && (dest || block))
        out = block.nil? ? (dest || String.new) : ReadAdapter.new(block)
        if @body_reader.nil?
          out << @body
        else
          @body_reader.read_entity_body(self, out, @decode_content)
        end
        @body = out
      end
      @body_reader = nil
      @read = true
      @body
    end

    # The response itself, kept for compatibility as CRuby keeps it.
    def response = self
    def header = self

    # Raises unless the response is a 2xx, as CRuby's does. The message is the
    # code and the quoted reason (`404 "Not Found"`), the class comes from the
    # family (error_type below) and the exception carries the response.
    def value
      error! unless is_a?(HTTPSuccess)
    end

    def error!
      message = @code
      message = "#{message} #{@message.dump}" unless @message.nil?
      raise error_type.new(message, self)
    end

    # CRuby's EXCEPTION_TYPE of the family: a 3xx is retriable, a 4xx the
    # client's error, a 5xx fatal, and anything else a plain HTTPError.
    def error_type = self.class.exception_type

    # CRuby's: the class of the family's code (HTTPSuccess for a 2xx).
    def code_type = self.class

    HAS_BODY = true
    EXCEPTION_TYPE = HTTPError

    # Whether a response of this class may carry a body (HAS_BODY), and
    # the error #value raises for it (EXCEPTION_TYPE), as CRuby's.
    def self.body_permitted? = true
    def self.exception_type = HTTPError
  end

  # The response family. CRuby's success test is `res.is_a?(Net::HTTPSuccess)`
  # rather than a predicate on the code. Each status named by CRuby has its
  # own class; unlisted codes use their family or HTTPUnknownResponse.
  class HTTPInformation < HTTPResponse
    HAS_BODY = false
    def self.body_permitted? = false
  end

  class HTTPUnknownResponse < HTTPResponse; end
  class HTTPSuccess < HTTPResponse; end

  class HTTPRedirection < HTTPResponse
    EXCEPTION_TYPE = HTTPRetriableError
    def self.exception_type = HTTPRetriableError
  end

  class HTTPClientError < HTTPResponse
    EXCEPTION_TYPE = HTTPClientException
    def self.exception_type = HTTPClientException
  end

  class HTTPServerError < HTTPResponse
    EXCEPTION_TYPE = HTTPFatalError
    def self.exception_type = HTTPFatalError
  end

  class HTTPContinue < HTTPInformation; end
  class HTTPSwitchProtocol < HTTPInformation; end
  class HTTPProcessing < HTTPInformation; end
  class HTTPEarlyHints < HTTPInformation; end
  class HTTPOK < HTTPSuccess; end
  class HTTPCreated < HTTPSuccess; end
  class HTTPAccepted < HTTPSuccess; end
  class HTTPNonAuthoritativeInformation < HTTPSuccess; end
  class HTTPNoContent < HTTPSuccess
    HAS_BODY = false
    def self.body_permitted? = false
  end
  class HTTPResetContent < HTTPSuccess
    HAS_BODY = false
    def self.body_permitted? = false
  end
  class HTTPPartialContent < HTTPSuccess; end
  class HTTPMultiStatus < HTTPSuccess; end
  class HTTPAlreadyReported < HTTPSuccess; end
  class HTTPIMUsed < HTTPSuccess; end
  class HTTPMultipleChoices < HTTPRedirection; end
  class HTTPMovedPermanently < HTTPRedirection; end
  class HTTPFound < HTTPRedirection; end
  class HTTPSeeOther < HTTPRedirection; end
  class HTTPNotModified < HTTPRedirection
    HAS_BODY = false
    def self.body_permitted? = false
  end
  class HTTPUseProxy < HTTPRedirection; end
  class HTTPTemporaryRedirect < HTTPRedirection; end
  class HTTPPermanentRedirect < HTTPRedirection; end
  class HTTPBadRequest < HTTPClientError; end
  class HTTPUnauthorized < HTTPClientError; end
  class HTTPPaymentRequired < HTTPClientError; end
  class HTTPForbidden < HTTPClientError; end
  class HTTPNotFound < HTTPClientError; end
  class HTTPMethodNotAllowed < HTTPClientError; end
  class HTTPNotAcceptable < HTTPClientError; end
  class HTTPProxyAuthenticationRequired < HTTPClientError; end
  class HTTPRequestTimeout < HTTPClientError; end
  class HTTPConflict < HTTPClientError; end
  class HTTPGone < HTTPClientError; end
  class HTTPLengthRequired < HTTPClientError; end
  class HTTPPreconditionFailed < HTTPClientError; end
  class HTTPPayloadTooLarge < HTTPClientError; end
  class HTTPURITooLong < HTTPClientError; end
  class HTTPUnsupportedMediaType < HTTPClientError; end
  class HTTPRangeNotSatisfiable < HTTPClientError; end
  class HTTPExpectationFailed < HTTPClientError; end
  class HTTPMisdirectedRequest < HTTPClientError; end
  class HTTPUnprocessableEntity < HTTPClientError; end
  class HTTPLocked < HTTPClientError; end
  class HTTPFailedDependency < HTTPClientError; end
  class HTTPUpgradeRequired < HTTPClientError; end
  class HTTPPreconditionRequired < HTTPClientError; end
  class HTTPTooManyRequests < HTTPClientError; end
  class HTTPRequestHeaderFieldsTooLarge < HTTPClientError; end
  class HTTPUnavailableForLegalReasons < HTTPClientError; end
  class HTTPInternalServerError < HTTPServerError; end
  class HTTPNotImplemented < HTTPServerError; end
  class HTTPBadGateway < HTTPServerError; end
  class HTTPServiceUnavailable < HTTPServerError; end
  class HTTPGatewayTimeout < HTTPServerError; end
  class HTTPVersionNotSupported < HTTPServerError; end
  class HTTPVariantAlsoNegotiates < HTTPServerError; end
  class HTTPInsufficientStorage < HTTPServerError; end
  class HTTPLoopDetected < HTTPServerError; end
  class HTTPNotExtended < HTTPServerError; end
  class HTTPNetworkAuthenticationRequired < HTTPServerError; end

  # A request of any method: CRuby's Net::HTTPGenericRequest, the base of
  # HTTPRequest and so of Net::HTTP::Get and the rest, which code that
  # forwards a request of any method builds directly (#11347). The two flags
  # say whether the method's request and response carry a body.
  class HTTPGenericRequest
    include HTTPHeader

    attr_reader :method, :path, :decode_content, :body

    # An IO the body is read from as it goes out, in place of `body`, as
    # CRuby's: a body too large to hold, a file uploaded as it is read, a
    # body a proxy forwards. The request states its length (Content-Length)
    # or goes out chunked (Transfer-Encoding: chunked). Setting either of
    # body and body_stream drops the other.
    attr_reader :body_stream

    def body=(body)
      @body_stream = nil
      @body = body
    end

    def body_stream=(io)
      @body = nil
      @body_stream = io
    end

    def initialize(method, request_has_body, response_has_body, path, initheader = nil)
      @request_has_body = request_has_body
      @response_has_body = response_has_body
      __init_request(method, path, initheader)
    end

    def inspect
      "#<#{self.class} #{@method}>"
    end

    def request_body_permitted? = @request_has_body
    def response_body_permitted? = @response_has_body

    # CRuby's old name for response_body_permitted?.
    def body_exist?
      warn "Net::HTTPRequest#body_exist? is obsolete; use response_body_permitted?" if $VERBOSE
      response_body_permitted?
    end

    # CRuby's: the body Net::HTTP#request was handed, which may not join one
    # the request already holds; a request that permits a body and has none
    # gets an empty one.
    def set_body_internal(str)
      if !str.nil? && (!@body.nil? || !@body_stream.nil?)
        raise ArgumentError, "both of body argument and HTTPRequest#body set"
      end
      self.body = str unless str.nil?
      self.body = "" if @body.nil? && @body_stream.nil? && request_body_permitted?
      nil
    end

    # CRuby's: writes the request to sock (a Net::BufferedIO) with path
    # and HTTP version `ver` on its request line -- the body with its
    # Content-Length, or body_stream whole, chunked when Transfer-Encoding
    # says so, which needs one of the two.
    def exec(sock, ver, path)
      stream = @body_stream
      unless stream.nil?
        unless key?("content-length") || chunked?
          raise ArgumentError, "Content-Length not given and Transfer-Encoding is not `chunked'"
        end
        sock.write(__exec_header(ver, path))
        while (piece = __exec_piece(stream))
          next if piece.empty?
          sock.write(chunked? ? "#{piece.bytesize.to_s(16)}\r\n#{piece}\r\n" : piece)
        end
        sock.write("0\r\n\r\n") if chunked?
        return nil
      end
      body = @body
      self["content-length"] = body.bytesize.to_s unless body.nil?
      sock.write(__exec_header(ver, path) + body.to_s)
      nil
    end

    def __exec_header(ver, path)
      out = String.new
      out << "#{@method} #{path} HTTP/#{ver}\r\n"
      each_capitalized { |k, v| out << "#{k}: #{v}\r\n" }
      out << "\r\n"
      out
    end

    def __exec_piece(io)
      io.readpartial(16384)
    rescue EOFError
      nil
    end

    # `path` is a request path, or a URI -- CRuby takes either, and
    # `Net::HTTP::Post.new(uri, "Content-Type" => "application/json")` is the
    # spelling a caller reaches for when it already parsed the URL. A URI
    # contributes its `request_uri` (the path with the query), not its `to_s`,
    # which is the whole URL and would go out as an absolute request line.
    def __init_request(method, path, initheader)
      @method = method
      @path = if path.is_a?(URI::Generic)
        path.request_uri
      else
        (path.nil? || path.to_s.empty?) ? "/" : path.to_s
      end
      @header = {}
      @body = nil
      @body_stream = nil
      @decode_content = false
      # CRuby's initialize_http_header strips each value and so raises
      # NoMethodError for one without `strip`; this package strips a String
      # and lets the other shapes (an Array of values) through to `#[]=`.
      # A break in a String value raises with the header's name, as CRuby's.
      unless initheader.nil?
        initheader.each do |k, v|
          next if v.nil?
          v = v.strip if v.is_a?(String)
          if v.is_a?(String) && v.count("\r\n") > 0
            raise ArgumentError, "header #{k} has field value #{v.inspect}, this cannot include CR/LF"
          end
          self[k] = v
        end
      end
      # A caller's Accept-Encoding or Range, even set to nil, leaves the body
      # as it comes. Otherwise the request asks for gzip and deflate and
      # decodes them.
      explicit_encoding = initheader && initheader.keys.any? do |k|
        name = k.to_s.downcase
        name == "accept-encoding" || name == "range"
      end
      unless explicit_encoding
        self["Accept-Encoding"] = "gzip;q=1.0,deflate;q=0.6,identity;q=0.3"
        @decode_content = @method != "HEAD"
      end
      # The two headers CRuby's request carries unless the caller set them.
      self["Accept"] = "*/*" unless key?("accept")
      self["User-Agent"] = "Ruby" unless key?("user-agent")
    end

    # An Accept-Encoding set or added later leaves the body to the caller
    # too.
    def []=(name, value)
      @decode_content = false if name.to_s.downcase == "accept-encoding"
      super
    end

    def add_field(name, value)
      @decode_content = false if name.to_s.downcase == "accept-encoding"
      super
    end

    # The form sets the body, which drops a body_stream.
    def set_form_data(params, sep = "&")
      @body_stream = nil
      super
    end
  end

  # A request. CRuby builds these as Net::HTTP::Get.new(path) and friends;
  # the same shape is here so the same code compiles. (Here it also takes
  # the method name first, the form post_form and the helpers build.)
  class HTTPRequest < HTTPGenericRequest
    # The WebDAV methods give whether theirs carries a body; the others go
    # by the method's name.
    def initialize(method, path, initheader = nil, request_has_body = nil)
      has_body = request_has_body.nil? ? (method == "POST" || method == "PUT" || method == "PATCH") : request_has_body
      super(method, has_body, method != "HEAD", path, initheader)
    end
  end

  class HTTP
    HTTPVersion = "1.1".freeze

    # CRuby builds requests as Net::HTTP::Get.new(path) and friends. Same
    # spelling here, so the same code compiles.
    class Get < HTTPRequest
      METHOD = "GET"
      REQUEST_HAS_BODY = false
      RESPONSE_HAS_BODY = true

      def initialize(path, initheader = nil)
        super(METHOD, path, initheader, REQUEST_HAS_BODY)
      end
    end

    class Post < HTTPRequest
      METHOD = "POST"
      REQUEST_HAS_BODY = true
      RESPONSE_HAS_BODY = true

      def initialize(path, initheader = nil)
        super(METHOD, path, initheader, REQUEST_HAS_BODY)
      end
    end

    class Put < HTTPRequest
      METHOD = "PUT"
      REQUEST_HAS_BODY = true
      RESPONSE_HAS_BODY = true

      def initialize(path, initheader = nil)
        super(METHOD, path, initheader, REQUEST_HAS_BODY)
      end
    end

    class Patch < HTTPRequest
      METHOD = "PATCH"
      REQUEST_HAS_BODY = true
      RESPONSE_HAS_BODY = true

      def initialize(path, initheader = nil)
        super(METHOD, path, initheader, REQUEST_HAS_BODY)
      end
    end

    class Delete < HTTPRequest
      METHOD = "DELETE"
      REQUEST_HAS_BODY = false
      RESPONSE_HAS_BODY = true

      def initialize(path, initheader = nil)
        super(METHOD, path, initheader, REQUEST_HAS_BODY)
      end
    end

    class Head < HTTPRequest
      METHOD = "HEAD"
      REQUEST_HAS_BODY = false
      RESPONSE_HAS_BODY = false

      def initialize(path, initheader = nil)
        super(METHOD, path, initheader, REQUEST_HAS_BODY)
      end
    end

    class Options < HTTPRequest
      METHOD = "OPTIONS"
      REQUEST_HAS_BODY = false
      RESPONSE_HAS_BODY = true

      def initialize(path, initheader = nil)
        super(METHOD, path, initheader, REQUEST_HAS_BODY)
      end
    end

    class Trace < HTTPRequest
      METHOD = "TRACE"
      REQUEST_HAS_BODY = false
      RESPONSE_HAS_BODY = true

      def initialize(path, initheader = nil)
        super(METHOD, path, initheader, REQUEST_HAS_BODY)
      end
    end

    # The WebDAV methods (RFC 4918), as CRuby's requests.rb has them.
    class Propfind < HTTPRequest
      METHOD = "PROPFIND"
      REQUEST_HAS_BODY = true
      RESPONSE_HAS_BODY = true

      def initialize(path, initheader = nil)
        super(METHOD, path, initheader, REQUEST_HAS_BODY)
      end
    end

    class Proppatch < HTTPRequest
      METHOD = "PROPPATCH"
      REQUEST_HAS_BODY = true
      RESPONSE_HAS_BODY = true

      def initialize(path, initheader = nil)
        super(METHOD, path, initheader, REQUEST_HAS_BODY)
      end
    end

    class Mkcol < HTTPRequest
      METHOD = "MKCOL"
      REQUEST_HAS_BODY = true
      RESPONSE_HAS_BODY = true

      def initialize(path, initheader = nil)
        super(METHOD, path, initheader, REQUEST_HAS_BODY)
      end
    end

    class Copy < HTTPRequest
      METHOD = "COPY"
      REQUEST_HAS_BODY = false
      RESPONSE_HAS_BODY = true

      def initialize(path, initheader = nil)
        super(METHOD, path, initheader, REQUEST_HAS_BODY)
      end
    end

    class Move < HTTPRequest
      METHOD = "MOVE"
      REQUEST_HAS_BODY = false
      RESPONSE_HAS_BODY = true

      def initialize(path, initheader = nil)
        super(METHOD, path, initheader, REQUEST_HAS_BODY)
      end
    end

    class Lock < HTTPRequest
      METHOD = "LOCK"
      REQUEST_HAS_BODY = true
      RESPONSE_HAS_BODY = true

      def initialize(path, initheader = nil)
        super(METHOD, path, initheader, REQUEST_HAS_BODY)
      end
    end

    class Unlock < HTTPRequest
      METHOD = "UNLOCK"
      REQUEST_HAS_BODY = true
      RESPONSE_HAS_BODY = true

      def initialize(path, initheader = nil)
        super(METHOD, path, initheader, REQUEST_HAS_BODY)
      end
    end

    # Kept for compatibility, as CRuby keeps them: this is net/http 1.2.
    def self.version_1_2 = true
    def self.version_1_2? = true
    def self.version_1_1? = false

    class << self
      alias is_version_1_1? version_1_1?
      alias is_version_1_2? version_1_2?
    end

    def self.default_port = 80
    def self.http_default_port = 80
    def self.https_default_port = 443
    def self.socket_type = BufferedIO

    # An alias of new, as CRuby's.
    def self.newobj(address, port = 80, p_addr = :ENV, p_port = nil, p_user = nil, p_pass = nil, p_no_proxy = nil, p_use_ssl = nil)
      new(address, port, p_addr, p_port, p_user, p_pass, p_no_proxy, p_use_ssl)
    end

    # What a class made by Net::HTTP.Proxy connects through. `from_env`
    # reads the proxy from the environment (http_proxy, no_proxy) when a
    # connection is made, as CRuby's `Proxy(:ENV)` does.
    class ProxySettings
      attr_reader :from_env, :address, :port, :user, :pass, :use_ssl

      def initialize(from_env, address, port, user, pass, use_ssl)
        @from_env = from_env
        @address = address
        @port = port
        @user = user
        @pass = pass
        @use_ssl = use_ssl
      end
    end

    # The settings of each class Net::HTTP.Proxy made, keyed by that class.
    # CRuby keeps them in the class's own instance variables; Spinel keeps a
    # class-level instance variable of a class made at run time in one slot
    # for all the classes one `Class.new` makes, so two proxy classes would
    # share their settings there.
    # Threads share it: each use stands between Lock__.lock and Lock__.unlock,
    # with no call of a method in it (sp_sched_table_lock).
    PROXY_CLASSES = {}

    module Lock__
      native_func :lock,   [], :void, "sp_sched_table_lock"
      native_func :unlock, [], :void, "sp_sched_table_unlock"
    end
    private_constant :Lock__

    # CRuby's Net::HTTP.Proxy: a subclass of Net::HTTP whose connections go
    # through the proxy at p_addr (Net::HTTP itself when p_addr is nil):
    #
    #     Net::HTTP::Proxy("proxy.example", 8080).start("example.com") { |http| ... }
    #
    # The class is always a subclass of Net::HTTP, even when the receiver is
    # a subclass of it: Spinel's Class.new takes only a constant superclass.
    def self.Proxy(p_addr = :ENV, p_port = nil, p_user = nil, p_pass = nil, p_use_ssl = nil)
      return self if p_addr.nil?
      klass = Class.new(HTTP)
      settings = if p_addr == :ENV
        ProxySettings.new(true, nil, nil, p_user, p_pass, p_use_ssl)
      else
        ProxySettings.new(false, p_addr.to_s, p_port || default_port, p_user, p_pass, p_use_ssl)
      end
      Lock__.lock
      PROXY_CLASSES[klass] = settings
      Lock__.unlock
      klass
    end

    # The proxy settings of a class Net::HTTP.Proxy made, nil for any other.
    def self.__proxy_settings
      Lock__.lock
      settings = PROXY_CLASSES[self]
      Lock__.unlock
      settings
    end

    def self.proxy_class? = !__proxy_settings.nil?
    def self.proxy_address = __proxy_settings&.address
    def self.proxy_port = __proxy_settings&.port
    def self.proxy_user = __proxy_settings&.user
    def self.proxy_pass = __proxy_settings&.pass
    def self.proxy_use_ssl = __proxy_settings&.use_ssl

    attr_reader :address, :port
    attr_accessor :use_ssl, :open_timeout, :read_timeout, :write_timeout

    # CRuby's, handed to the TLS context the connection is made with. nil,
    # the default, leaves the context's own, VERIFY_PEER.
    attr_accessor :verify_mode, :verify_hostname, :cert_store

    # CRuby's `ssl_timeout` is the TLS SESSION timeout (it becomes
    # `SSLContext#timeout`), how long a cached session may be resumed -- not
    # a deadline on the handshake. This client caches no sessions, so there
    # is nothing for it to govern; it is held so a program that sets it
    # compiles and reads back what it wrote. The handshake is bounded by the
    # connect path's own timeouts, as before.
    attr_accessor :ssl_timeout

    # How long, in seconds, a session's idle connection may be reused before
    # `begin_transport` opens a new one, as CRuby's: 2 by default.
    attr_accessor :keep_alive_timeout

    # How many times an idempotent request (GET, HEAD, PUT, DELETE, OPTIONS,
    # TRACE) is sent again when its connection fails before the response
    # arrives, as CRuby's: 1 by default. A connection the server closed while
    # it sat idle fails that way.
    attr_reader :max_retries

    def max_retries=(retries)
      retries = retries.to_int
      raise ArgumentError, "max_retries should be non-negative integer number" if retries < 0
      @max_retries = retries
    end

    # The address to CONNECT to, when it differs from the address the request
    # is addressed to. An application that resolves a hostname itself and then
    # pins the result -- which is how a Rails app defends against DNS
    # rebinding, resolving once and connecting to that literal -- passes the
    # resolved IP here and keeps the hostname for `Host:` and for the TLS
    # certificate. Held as a String rather than nil-or-String: empty means
    # unset. CRuby's reader answers nil there, and this one answers "".
    attr_accessor :ipaddr

    # CRuby's positional proxy arguments, `Net::HTTP.new(host, port, p_addr,
    # p_port, p_user, p_pass, p_no_proxy)`. The default, `:ENV`, reads the
    # proxy from the environment when the connection is made (http_proxy,
    # https_proxy, no_proxy; URI::Generic#find_proxy). `nil` makes the
    # connection direct -- the spelling a Rails app uses to keep an egress
    # proxy from re-resolving an address it pinned (see `ipaddr` above). A
    # class made by Net::HTTP.Proxy hands its own settings to each instance,
    # and the arguments are not read.
    def initialize(address, port = 80, p_addr = :ENV, p_port = nil, p_user = nil, p_pass = nil, p_no_proxy = nil, p_use_ssl = nil)
      settings = self.class.__proxy_settings
      @proxy_from_env = false
      @proxy_address = nil
      @proxy_port = nil
      @proxy_user = nil
      @proxy_pass = nil
      @proxy_use_ssl = nil
      @proxy_uri = nil
      @proxy_uri_found = false
      if !settings.nil?
        @proxy_from_env = settings.from_env
        @proxy_address = settings.address
        @proxy_port = settings.port
        @proxy_user = settings.user
        @proxy_pass = settings.pass
        @proxy_use_ssl = settings.use_ssl
      elsif p_addr == :ENV
        @proxy_from_env = true
      elsif !p_addr.nil?
        # CRuby's p_no_proxy: the hosts the proxy is not used for, as no_proxy.
        unless !p_no_proxy.nil? && !URI::Generic.use_proxy?(address, address, port, p_no_proxy)
          @proxy_address = p_addr.to_s
          @proxy_port = p_port || HTTP.default_port
          @proxy_user = p_user
          @proxy_pass = p_pass
          @proxy_use_ssl = p_use_ssl
        end
      end
      @address = address
      @port = port
      @ipaddr = ""
      @use_ssl = false
      @open_timeout = 60
      @read_timeout = 60
      @write_timeout = 60
      @ssl_timeout = nil
      @keep_alive_timeout = 2
      @max_retries = 1
      @one_shot = false
      @reusable = false
      @last_communicated = 0.0
      @verify_mode = nil
      @verify_hostname = nil
      @cert_store = nil
      @wire_buffer = String.new
      @wire_socket = nil
      @debug_output = nil
      @socket = nil
      @tls = nil
      @fresh = false
      @started = false
    end

    # Where the session is traced: the connection opened and closed, each
    # request as written -- its headers and body whole, credentials included
    # -- and each response line as read, with the response body reported by
    # its length. CRuby's `<-` and `->` spelling. Like CRuby's, for debugging
    # only, never in production: the trace carries whatever the request does.
    def set_debug_output(output)
      # Without CRuby's `uplevel: 1`: Spinel has no caller location to prefix.
      warn "Net::HTTP#set_debug_output called after HTTP started" if started?
      @debug_output = output
    end

    def use_ssl?
      @use_ssl
    end

    def started?
      @started
    end

    def inspect
      "#<#{self.class} #{@address}:#{@port} open=#{started?}>"
    end

    # Net::HTTP.start(host, port, use_ssl: true) { |http| ... }
    # `ipaddr:` is the connect target; `Host:` and the TLS hostname stay
    # `address`. `nil` reads as unset, which is what CRuby's default is.
    # The positional proxy arguments are new's (p_addr :ENV reads the
    # environment); a class made by Net::HTTP.Proxy connects through its own.
    def self.start(address, port = 80, p_addr = :ENV, p_port = nil, p_user = nil, p_pass = nil,
                   use_ssl: false, ipaddr: nil,
                   open_timeout: 60, read_timeout: 60, write_timeout: 60)
      http = new(address, port, p_addr, p_port, p_user, p_pass)
      http.use_ssl = use_ssl
      http.ipaddr = ipaddr.to_s
      http.open_timeout = open_timeout
      http.read_timeout = read_timeout
      http.write_timeout = write_timeout
      return http.start unless block_given?
      http.start { |h| yield h }
    end

    # Net::HTTP.get(uri, headers) or (host, path, port) -> the body String.
    def self.get(uri_or_host, path_or_headers = nil, port = nil)
      get_response(uri_or_host, path_or_headers, port).body
    end

    # Net::HTTP.get_response(uri, headers) or (host, path, port) ->
    # HTTPResponse.
    def self.get_response(uri_or_host, path_or_headers = nil, port = nil, &block)
      if path_or_headers.is_a?(String)
        return new(uri_or_host.to_s, port || 80).start { |h| h.request_get(path_or_headers, &block) }
      end
      headers = path_or_headers
      u = URI(uri_or_host)
      https = u.scheme == "https"
      http = new(u.host, u.port)
      http.use_ssl = https
      http.start { |h| h.request(HTTPRequest.new("GET", u.request_uri, headers), &block) }
    end

    def self.post(uri, body, headers = nil)
      u = URI(uri)
      http = new(u.host, u.port)
      http.use_ssl = (u.scheme == "https")
      http.start { |h| h.post(u.request_uri, body, headers) }
    end

    def self.put(uri, body, headers = nil)
      u = URI(uri)
      http = new(u.host, u.port)
      http.use_ssl = (u.scheme == "https")
      http.start { |h| h.put(u.request_uri, body, headers) }
    end

    def self.post_form(uri, params)
      u = URI(uri)
      req = HTTPRequest.new("POST", u.request_uri)
      req.set_form_data(params)
      http = new(u.host, u.port)
      http.use_ssl = (u.scheme == "https")
      http.start { |h| h.request(req) }
    end

    # With a block, the session lasts for the block: CRuby opens it, yields
    # self, closes it in an ensure and answers the block's value. Without
    # one, the session stays open until `finish`. Both open it through
    # do_start, as CRuby's does, so a subclass or a reopening that redefines
    # start around do_start and do_finish keeps working.
    def start
      raise IOError, "HTTP session already opened" if @started
      # CRuby's `return yield(self)` from inside the ensure, spelled as one
      # if/else: Spinel refuses a return through ensure whose value is not
      # the type the method's other exit answers.
      if block_given?
        begin
          do_start
          yield self
        ensure
          do_finish
        end
      else
        do_start
        self
      end
    end

    def do_start
      connect
      @started = true
    end
    private :do_start

    # CRuby's names for the connection lifecycle, and private as they are
    # there: `connect` opens the socket (and the TLS session), and
    # `begin_transport(req)` runs before each request is written, connecting
    # again when the last one was closed. A subclass -- or a module included
    # into one -- may override either and call super to follow a connection
    # through its stages; a pool does, to tell a dead idle connection (a
    # failure before the write) from a request the server may have.
    def connect
      via_proxy = proxy?
      if via_proxy && @proxy_use_ssl
        raise NotImplementedError, "net/http: a proxy spoken to over TLS (p_use_ssl) is not supported"
      end
      conn_addr = via_proxy ? proxy_address.to_s : conn_address
      conn_port = via_proxy ? proxy_port.to_i : @port
      debug "opening connection to #{conn_addr}:#{conn_port}..."
      @socket = connect_with_timeout(conn_addr, conn_port)
      debug "opened"
      if @use_ssl
        proxy_tunnel if via_proxy
        begin
          context = OpenSSL::SSL::SSLContext.new
          # CRuby's ssl_parameters: set_params with the settings the program gave, which leaves VERIFY_PEER and
          # verify_hostname for the ones it did not
          params = {}
          params[:verify_mode] = @verify_mode unless @verify_mode.nil?
          params[:verify_hostname] = @verify_hostname unless @verify_hostname.nil?
          params[:cert_store] = @cert_store unless @cert_store.nil?
          context.set_params(params)
          tls = OpenSSL::SSL::SSLSocket.new(@socket, context)
        rescue NameError
          raise "net/http: an https request needs the openssl package (require \"openssl\")"
        end
        tls.hostname = @address
        @tls = tls
        # TCP and TLS each get open_timeout, rather than sharing a deadline.
        deadline = @open_timeout && Process.clock_gettime(Process::CLOCK_MONOTONIC) + @open_timeout
        loop do
          raise OpenTimeout if deadline && deadline <= Process.clock_gettime(Process::CLOCK_MONOTONIC)
          step = tls.connect_nonblock(exception: false)
          break unless step == :wait_readable || step == :wait_writable
          remaining = deadline ? deadline - Process.clock_gettime(Process::CLOCK_MONOTONIC) : nil
          raise OpenTimeout if remaining && remaining <= 0
          ready = step == :wait_readable ? IO.select([@socket], nil, nil, remaining) : IO.select(nil, [@socket], nil, remaining)
          raise OpenTimeout if ready.nil?
        end
        # CRuby's: the name is checked unless verify_mode is VERIFY_NONE itself, so a mode such as 0.5, which
        # OpenSSL takes as 0, checks it too
        tls.post_connection_check(@address) if context.verify_mode != OpenSSL::SSL::VERIFY_NONE && context.verify_hostname
      end
      @fresh = true
      nil
    rescue StandardError
      close_socket
      raise
    end

    # Closes the session, and raises IOError when none is open, as CRuby's
    # does. The package's own teardown goes through do_finish instead, which
    # is silent: a start whose connect failed has nothing open, and a block
    # given to Net::HTTP.start may have finished the session itself.
    def finish
      raise IOError, "HTTP session not yet started" unless started?
      do_finish
    end

    def do_finish
      close_socket
      @started = false
      nil
    end

    def close_socket
      @wire_buffer = String.new
      @wire_socket = nil
      @tls.sysclose unless @tls.nil?
      @socket.close unless @socket.nil?
      @tls = nil
      @socket = nil
      @fresh = false
      @reusable = false
      nil
    end
    private :do_finish

    # open_timeout, honoured rather than stored: TCPSocket's own connect
    # deadline, as CRuby's connect uses, which reads a refused connection
    # from the socket's error. A timeout of 0 or less means "no limit",
    # which is how CRuby reads nil there.
    def connect_with_timeout(host = conn_address, port = @port)
      limit = @open_timeout.nil? ? 0 : @open_timeout
      return TCPSocket.new(host, port) if limit <= 0
      TCPSocket.new(host, port, connect_timeout: limit)
    rescue IO::TimeoutError
      raise OpenTimeout
    end

    # An https connection through a proxy: CONNECT asks the proxy for a
    # tunnel to address:port, and TLS is spoken through it. A proxy that
    # refuses (407 for credentials it wants) raises its answer's error, as
    # CRuby's HTTPResponse#value does.
    def proxy_tunnel
      @wire_buffer = String.new
      @wire_socket = @socket
      buf = "CONNECT #{conn_address}:#{@port} HTTP/1.1\r\nHost: #{@address}:#{@port}\r\n"
      user = proxy_user
      unless user.nil?
        buf << "Proxy-Authorization: Basic #{["#{user}:#{proxy_pass}"].pack("m0")}\r\n"
      end
      buf << "\r\n"
      debug "<- #{buf.dump}"
      wire_write(buf)
      status = wire_gets
      raise EOFError, "end of file reached" if status.nil?
      debug "-> #{status.dump}"
      line = status.chomp
      m = /\AHTTP(?:\/(\d+\.\d+))?\s+(\d\d\d)(?:\s+(.*))?\z/.match(line)
      raise HTTPBadResponse, "wrong status line: #{line.dump}" if m.nil?
      res = HTTPResponse.response_class(m[2].to_s).new(m[1].to_s, m[2].to_s, m[3].to_s.strip)
      while (line = wire_gets)
        debug "-> #{line.dump}"
        break if line.strip.empty?
      end
      res.value
      # What the proxy sent past its answer belongs to the TLS session.
      raise HTTPBadResponse, "net/http: the proxy sent data after its CONNECT answer" unless @wire_buffer.empty?
      nil
    end
    private :proxy_tunnel

    # CRuby's private hook for the address the socket connects to: the pinned
    # `ipaddr` when one is set, otherwise `address`. A reopening of Net::HTTP
    # that redefines it to connect somewhere else reaches every connect here.
    def conn_address
      @ipaddr.empty? ? address : @ipaddr
    end
    private :conn_address

    def debug(message)
      out = @debug_output
      return if out.nil?
      out << message
      out << "\n"
      nil
    end
    private :debug

    # With a block, the body goes to it in pieces as they arrive; with dest,
    # it is appended to dest. As in CRuby, so do post and patch.
    def get(path, headers = nil, dest = nil, &block)
      send_entity(HTTPRequest.new("GET", path, headers), dest, &block)
    end

    def head(path, headers = nil)
      req = HTTPRequest.new("HEAD", path, headers)
      request(req)
    end

    def post(path, body, headers = nil, dest = nil, &block)
      req = HTTPRequest.new("POST", path, headers)
      req.body = body
      send_entity(req, dest, &block)
    end

    def put(path, body, headers = nil)
      req = Put.new(path, headers)
      req.body = body
      request(req)
    end

    def patch(path, body, headers = nil, dest = nil, &block)
      req = Patch.new(path, headers)
      req.body = body
      send_entity(req, dest, &block)
    end

    # The response goes to the block before its body is read, so the block
    # can read it in pieces with read_body.
    def request_get(path, headers = nil, &block)
      request(Get.new(path, headers), &block)
    end

    def request_head(path, headers = nil, &block)
      request(Head.new(path, headers), &block)
    end

    def request_post(path, body, headers = nil, &block)
      req = Post.new(path, headers)
      req.body = body
      request(req, &block)
    end

    def request_put(path, body, headers = nil, &block)
      req = Put.new(path, headers)
      req.body = body
      request(req, &block)
    end

    alias get2 request_get
    alias head2 request_head
    alias post2 request_post
    alias put2 request_put

    def send_entity(req, dest, &block)
      res = nil
      request(req) do |r|
        r.read_body(dest, &block)
        res = r
      end
      res
    end
    private :send_entity

    # A constant, not a literal in the signature: where some caller hands the
    # request classes a Hash of mixed keys, the literal widened with them and
    # the parameter did not, and every one-argument delete was refused.
    DELETE_HEADERS = { "Depth" => "Infinity" }.freeze
    private_constant :DELETE_HEADERS

    # Sends Depth: Infinity unless headers are given, as in CRuby.
    def delete(path, headers = DELETE_HEADERS)
      request(Delete.new(path, headers))
    end

    def options(path, headers = nil)
      request(Options.new(path, headers))
    end

    def trace(path, headers = nil)
      request(Trace.new(path, headers))
    end

    def propfind(path, body = nil, initheader = { "Depth" => "0" })
      __request_with_body(Propfind.new(path, initheader), body)
    end

    def proppatch(path, body, initheader = nil)
      __request_with_body(Proppatch.new(path, initheader), body)
    end

    def mkcol(path, body = nil, initheader = nil)
      __request_with_body(Mkcol.new(path, initheader), body)
    end

    def copy(path, initheader = nil)
      request(Copy.new(path, initheader))
    end

    def move(path, initheader = nil)
      request(Move.new(path, initheader))
    end

    def lock(path, body, initheader = nil)
      __request_with_body(Lock.new(path, initheader), body)
    end

    def unlock(path, body, initheader = nil)
      __request_with_body(Unlock.new(path, initheader), body)
    end

    def __request_with_body(req, body)
      req.body = body unless body.nil?
      request(req)
    end

    # Whether the connection goes through a proxy: the one given to new or
    # Net::HTTP.Proxy, or under :ENV the one the environment names for this
    # host (proxy_uri).
    def proxy?
      @proxy_from_env ? !proxy_uri.nil? : !@proxy_address.nil?
    end

    def proxy_from_env? = @proxy_from_env

    # The proxy the environment names for http://address:port, nil for none;
    # looked up once, as CRuby's.
    def proxy_uri
      return nil unless @proxy_from_env
      unless @proxy_uri_found
        @proxy_uri = URI::HTTP.new("http", nil, address, port, nil, "", nil, nil, nil).find_proxy
        @proxy_uri_found = true
      end
      @proxy_uri
    end

    def proxy_address
      @proxy_from_env ? proxy_uri&.hostname : @proxy_address
    end

    def proxy_port
      @proxy_from_env ? proxy_uri&.port : @proxy_port
    end

    # Under :ENV the proxy URI's userinfo, unescaped, as CRuby reads it on a
    # system whose environment is private to its user.
    def proxy_user
      return @proxy_user unless @proxy_from_env
      user = proxy_uri&.user
      user.nil? ? nil : URI.decode_uri_component(user)
    end

    def proxy_pass
      return @proxy_pass unless @proxy_from_env
      pass = proxy_uri&.password
      pass.nil? ? nil : URI.decode_uri_component(pass)
    end

    alias proxyaddr proxy_address
    alias proxyport proxy_port

    # CRuby's writers, read when the next connection is made.
    attr_writer :proxy_address, :proxy_port, :proxy_user, :proxy_pass

    def proxy_from_env=(value)
      @proxy_from_env = value
      @proxy_uri = nil
      @proxy_uri_found = false
      value
    end

    def send_request(name, path, body = nil, headers = nil)
      req = HTTPGenericRequest.new(name, !body.nil?, name != "HEAD", path, headers)
      req.body = body unless body.nil?
      request(req)
    end

    # Keep the connection alive through the block, then consume an unread body.
    # An explicit block parameter also keeps the no-block spelling callable.
    # A request with no session is the session's only one, and asks the
    # server to close after it, as CRuby's does (write_request).
    def request(req, body = nil, &blk)
      # (ahead of the transport: a body given twice leaves the session open)
      req.set_body_internal(body)
      __request(req, &blk)
    end

    def __request(req, &blk)
      if !req.body_stream.nil? && !req.key?("content-length") && !req.chunked?
        raise ArgumentError, "Content-Length not given and Transfer-Encoding is not `chunked'"
      end
      # Plain http through a proxy carries its credentials on each request;
      # https gave them to the proxy once, on CONNECT (proxy_tunnel).
      user = proxy_user
      req.proxy_basic_auth(user, proxy_pass) unless user.nil? || @use_ssl
      started = @started
      start unless started
      @one_shot = !started
      res = perform(req)
      blk.call(res) unless blk.nil?
      res.body
      end_transport(req, res)
      res
    rescue StandardError
      socket = @socket
      close_socket
      @socket = socket # The next transport hook sees a closed socket, as on CRuby.
      raise
    ensure
      do_finish unless started
    end

    IDEMPOTENT_METHODS = %w[GET HEAD PUT DELETE OPTIONS TRACE].freeze

    # CRuby's transport_request: a connection that fails before the response
    # arrives (the server closed it while it sat idle, reset it, or stopped
    # reading the request) is opened again and an idempotent request sent
    # again, max_retries times. A POST is not: the server may have acted on
    # it. Nor is a request whose body came from body_stream, which was read
    # as it went and cannot be read again; Go's Transport refuses the same.
    def perform(req)
      count = 0
      begin
        begin_transport(req)
        write_request(req)
        read_response(req.method, req.decode_content)
      rescue EOFError, IOError, Errno::ECONNRESET, Errno::ECONNABORTED, Errno::EPIPE, ReadTimeout, WriteTimeout => e
        raise if count >= @max_retries || !IDEMPOTENT_METHODS.include?(req.method) || !req.body_stream.nil?
        debug "Conn close because of error #{e.message}, and retry"
        close_socket
        count += 1
        retry
      end
    end

    # A connection is reused while it is alive: kept after the last response
    # (end_transport), idle for no longer than keep_alive_timeout, and with
    # nothing to read, which an idle connection has only when the server
    # closed it or said something unasked. Otherwise a new one is opened.
    def begin_transport(req)
      if @socket.nil?
        connect
      elsif !@fresh
        reuse = @reusable
        if reuse && Process.clock_gettime(Process::CLOCK_MONOTONIC) - @last_communicated > @keep_alive_timeout
          debug "Conn close because of keep_alive_timeout"
          reuse = false
        end
        if reuse && !IO.select([@socket], nil, nil, 0).nil?
          debug "Conn close because of EOF"
          reuse = false
        end
        unless reuse
          close_socket
          connect
        end
      end
      @fresh = false
      @reusable = false
      nil
    end

    # After the response's body is read: the connection is kept for the next
    # request unless either side asked to close it, or the server speaks
    # HTTP/1.0 and did not ask to keep it (CRuby's keep_alive?).
    def end_transport(req, res)
      keep = !@one_shot && !req["connection"].to_s.downcase.include?("close") && !@socket.nil?
      if keep
        conn = res["connection"].to_s.downcase
        keep = res.http_version == "1.0" || res.http_version.empty? ? conn.include?("keep-alive") : !conn.include?("close")
      end
      @reusable = keep
      if keep
        debug "Conn keep-alive"
        @last_communicated = Process.clock_gettime(Process::CLOCK_MONOTONIC)
      else
        debug "Conn close"
        close_socket
      end
      nil
    end
    private :connect, :begin_transport, :end_transport, :close_socket

    # ---- the wire ----

    # Each wait for the socket to take more bytes is bounded by
    # write_timeout, as CRuby's is: a peer that stops reading raises
    # WriteTimeout instead of holding the request forever. nil waits without
    # a limit. The request goes out in slices of at most 64 KB, so a large
    # body is not copied again after every partial write.
    def wire_write(s)
      offset = 0
      size = s.bytesize
      while offset < size
        piece = s.byteslice(offset, 65536)
        n = @tls.nil? ? @socket.write_nonblock(piece, exception: false) : @tls.syswrite_nonblock(piece, exception: false)
        if n.is_a?(Integer)
          offset += n
        elsif n.nil?
          raise EOFError, "end of file reached"
        else
          ready = n == :wait_readable ? IO.select([@socket], nil, nil, @write_timeout) : IO.select(nil, [@socket], nil, @write_timeout)
          raise WriteTimeout if ready.nil?
        end
      end
      nil
    end

    def wire_gets
      while (index = @wire_buffer.index("\n")).nil?
        chunk = wire_receive(16384)
        break if chunk.nil?
        @wire_buffer << chunk
      end
      return nil if @wire_buffer.empty?
      n = index.nil? ? @wire_buffer.bytesize : index + 1
      line = @wire_buffer.byteslice(0, n)
      @wire_buffer = @wire_buffer.byteslice(n, @wire_buffer.bytesize).to_s
      line
    end

    def wire_read(n)
      return wire_receive(n) if @wire_buffer.empty?
      chunk = @wire_buffer.byteslice(0, n)
      @wire_buffer = @wire_buffer.byteslice(chunk.bytesize, @wire_buffer.bytesize).to_s
      chunk
    end

    # Try buffered TLS data before waiting; each read has its own deadline.
    def wire_receive(n)
      loop do
        deadline = @read_timeout && Process.clock_gettime(Process::CLOCK_MONOTONIC) + @read_timeout
        chunk = @tls.nil? ? @socket.read_nonblock(n, exception: false) : @tls.sysread_nonblock(n, exception: false)
        return chunk unless chunk == :wait_readable || chunk == :wait_writable
        remaining = deadline ? deadline - Process.clock_gettime(Process::CLOCK_MONOTONIC) : nil
        raise ReadTimeout if remaining && remaining <= 0
        ready = chunk == :wait_readable ? IO.select([@socket], nil, nil, remaining) : IO.select(nil, [@socket], nil, remaining)
        raise ReadTimeout if ready.nil?
      end
    end

    def wire_read_all
      body = String.new
      while (chunk = wire_read(16384))
        body << chunk
      end
      body
    end

    # CRuby's: the host the request is addressed to, with the port unless it
    # is the scheme's default, which is what a virtual host on a
    # non-standard port depends on. An IPv6 address goes in brackets.
    def addr_port
      addr = @address.include?(":") ? "[#{@address}]" : @address
      @port == (@use_ssl ? 443 : 80) ? addr : "#{addr}:#{@port}"
    end

    # The request target: a proxy asked for plain http wants the absolute
    # URI; https goes through a CONNECT tunnel and keeps the path.
    def edit_path(path)
      return path if @use_ssl || path.start_with?("ftp://") || !proxy?
      "http://#{addr_port}#{path}"
    end
    private :addr_port, :edit_path

    def write_request(req)
      out = String.new
      out << "#{req.method} #{edit_path(req.path)} HTTP/1.1\r\n"
      # The default Host goes out only when the request carries none, as
      # CRuby's `req['host'] ||= addr_port`.
      out << "Host: #{addr_port}\r\n" unless req.key?("host")
      have_len = false
      req.each_capitalized do |k, v|
        have_len = true if k == "Content-Length"
        out << "#{k}: #{v}\r\n"
      end
      stream = req.body_stream
      body = req.body.to_s
      # A request that carries a body states its length even when it is
      # zero, as CRuby's does; some servers answer 411 without it. One read
      # from body_stream states its own (see #request).
      out << "Content-Length: #{body.bytesize}\r\n" if stream.nil? && !have_len && (req.request_body_permitted? || !body.empty?)
      out << "Connection: close\r\n" if @one_shot && !req.key?("connection")
      out << "\r\n"
      out << body
      debug "<- #{out.dump}"
      wire_write(out)
      write_body_stream(stream, req.chunked?, req["content-length"].to_i) unless stream.nil?
      nil
    end

    # The body read from body_stream in pieces of 16 KB, as CRuby's
    # copy_stream reads it: each piece a chunk when the request is chunked,
    # else written as it is. A stream that gives more than Content-Length
    # stops before the extra bytes, which the server would take for the next
    # request; one that gives fewer leaves the server waiting. Either is an
    # ArgumentError and the connection closes, as Go's Transport has it;
    # CRuby writes whatever the stream gives.
    def write_body_stream(io, chunked, length)
      sent = 0
      while (piece = read_piece(io))
        next if piece.empty?
        if chunked
          wire_write("#{piece.bytesize.to_s(16)}\r\n#{piece}\r\n")
        else
          if sent + piece.bytesize > length
            raise ArgumentError, "body_stream gave more than the #{length} bytes of Content-Length"
          end
          wire_write(piece)
        end
        sent += piece.bytesize
      end
      if chunked
        wire_write("0\r\n\r\n")
      elsif sent != length
        raise ArgumentError, "body_stream gave #{sent} bytes, Content-Length is #{length}"
      end
      nil
    end

    def read_piece(io)
      io.readpartial(16384)
    rescue EOFError
      nil
    end

    def read_response(method, decode_content)
      # Connection hooks may be overridden; the buffer belongs to its socket.
      unless @wire_socket.equal?(@socket)
        @wire_buffer = String.new
        @wire_socket = @socket
      end
      version = ""
      code = ""
      message = ""
      headers = {}
      fields = {}
      # An informational response (100 Continue, 103 Early Hints) comes
      # before the final one on the same connection and is not the answer:
      # read past it, as CRuby does, or its successor was taken for its body.
      # 101 Switching Protocols is final -- the connection is someone else's
      # after it.
      loop do
        status = wire_gets
        raise EOFError, "end of file reached" if status.nil?
        debug "-> #{status.dump}"
        # CRuby's check of the status line: HTTP, an optional version, a
        # three-digit code and an optional reason.
        line = status.chomp
        m = /\AHTTP(?:\/(\d+\.\d+))?\s+(\d\d\d)(?:\s+(.*))?\z/.match(line)
        raise HTTPBadResponse, "wrong status line: #{line.dump}" if m.nil?
        version = m[1].to_s
        code = m[2].to_s
        message = m[3].to_s.strip

        headers = {}
        fields = {}
        while (line = wire_gets)
          debug "-> #{line.dump}"
          line = line.strip
          break if line.empty?
          ci = line.index(":")
          next if ci.nil?
          name = line[0, ci].downcase
          value = line[(ci + 1)..-1].to_s.strip
          (fields[name] ||= []) << value
          headers[name] = fields[name].join(", ")
        end
        break unless code[0, 1] == "1" && code != "101"
      end

      # A HEAD answer, a 1xx, 204 and 304 carry no body whatever their
      # headers say (RFC 9112 s6.3): reading one waited for bytes that never
      # come, until the server closed the connection. Their #body is nil,
      # as CRuby's is.
      bodyless = method == "HEAD" || code[0, 1] == "1" || code == "204" || code == "304"
      res = build_response(version, code, message, headers, nil, fields)
      res.__body_from(self, decode_content) unless bodyless
      res
    end

    # `res` is the response whose body this is: its headers say how the body
    # is framed and encoded, and decoding drops Content-Encoding and restates
    # Content-Length there, as CRuby's inflater does.
    def read_entity_body(res, dest, decode_content)
      encoded = decode_content && !res.key?("content-range") &&
        ["gzip", "x-gzip", "deflate"].include?(res["content-encoding"].to_s.downcase)
      if encoded
        body = String.new
        read_framed_body(res, body)
        dest << decode_body(res, body)
      else
        read_framed_body(res, dest)
        if decode_content && !res.key?("content-range") &&
            ["identity", "none"].include?(res["content-encoding"].to_s.downcase)
          res.delete("content-encoding")
        end
      end
      dest
    end

    def read_framed_body(res, dest)
      if res["transfer-encoding"].to_s.downcase.split(",").last.to_s.strip == "chunked"
        read_chunked(dest)
      elsif res.key?("content-length")
        read_length(res["content-length"].to_i, dest)
      else
        while (chunk = wire_read(16384))
          break if chunk.empty?
          dest << chunk
        end
      end
    end

    def read_length(n, dest)
      while n > 0
        chunk = wire_read([n, 16384].min).to_s
        break if chunk.empty?
        dest << chunk
        n -= chunk.bytesize
      end
    end

    # Inflates a gzip or deflate body once it is read whole. A Content-Range
    # answer is a slice of the encoded body, so it stays as it came.
    def decode_body(res, body)
      return body if res.key?("content-range")
      encoding = res["content-encoding"].to_s.downcase
      case encoding
      when "gzip", "x-gzip", "deflate"
        body = Zlib.raw_inflate(body, 32 + Zlib::MAX_WBITS) unless body.empty?
        res.delete("content-encoding")
        res["content-length"] = body.bytesize.to_s if res.key?("content-length")
      when "identity", "none"
        res.delete("content-encoding")
      end
      body
    end

    # The class a status code names. Specific first, then the family by its
    # leading digit, so an unlisted 2xx is still a Net::HTTPSuccess and
    # `res.is_a?(Net::HTTPSuccess)` answers what it should.
    def build_response(version, code, message, headers, body, fields = nil)
      HTTPResponse.response_class(code).new(version, code, message, headers, body, fields)
    end

    # Chunked transfer: each chunk is a hex length line, the bytes, then CRLF.
    # A zero length ends it, and the trailer that may follow is read to the
    # blank line so the connection is left where the caller expects.
    def read_chunked(out)
      loop do
        line = wire_gets
        break if line.nil?
        size = line.strip.split(";")[0].to_s.to_i(16)
        if size == 0
          while (t = wire_gets)
            break if t.strip.empty?
          end
          break
        end
        read_length(size, out)
        wire_gets                    # the CRLF after the chunk
      end
      out
    end
  end
end
