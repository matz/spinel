# Spinel bundled `open-uri` -- HTTP and HTTPS resource opener over Net::HTTP.
require "uri"
require "net/http"
require "stringio"
require "tempfile"
require "time"

module OpenURI
  VERSION = "0.5.0"

  Options = {
    proxy: true,
    proxy_http_basic_authentication: true,
    progress_proc: true,
    content_length_proc: true,
    http_basic_authentication: true,
    read_timeout: true,
    open_timeout: true,
    ssl_ca_cert: true,
    ssl_verify_mode: true,
    redirect: true,
    max_redirects: true,
    request_specific_fields: true
  }

  class HTTPError < StandardError
    attr_reader :io

    def initialize(message, io)
      super(message)
      @io = io
    end
  end

  class HTTPRedirect < HTTPError
    attr_reader :uri

    def initialize(message, io, uri)
      super(message, io)
      @uri = uri
    end
  end

  class TooManyRedirects < HTTPError
  end

  module Meta
    attr_accessor :status, :base_uri
    attr_reader :meta, :metas

    def meta_init(src = nil)
      if src
        @status = src.status
        @base_uri = src.base_uri
        @meta = src.meta ? src.meta.dup : {}
        @metas = src.metas ? src.metas.dup : {}
      else
        @meta = {}
        @metas = {}
      end
      self
    end

    def self.init(obj, src = nil)
      obj.meta_init(src)
    end

    def meta_add_field2(name, values)
      key = name.downcase
      @meta ||= {}
      @metas ||= {}
      @metas[key] = values.map { |v| v.to_s }
      @meta[key] = @metas[key].join(", ")
    end

    def meta_add_field(name, value)
      meta_add_field2(name, [value])
    end

    def last_modified
      v = @meta && @meta["last-modified"]
      v ? Time.httpdate(v) : nil
    end

    def content_type_parse
      v = @meta && @meta["content-type"]
      return nil unless v
      parts = v.split(";")
      main = parts[0].to_s.strip.downcase
      return nil if main.empty?
      params = []
      parts[1..-1].each do |part|
        idx = part.index("=")
        next unless idx
        k = part[0, idx].strip.downcase
        val = part[(idx + 1)..-1].strip
        if val.length >= 2 && val.start_with?("\"") && val.end_with?("\"")
          val = val[1..-2]
        end
        params << [k, val]
      end
      [main, params]
    end

    def content_type
      parsed = content_type_parse
      parsed ? parsed[0] : "application/octet-stream"
    end

    def charset
      parsed = content_type_parse
      if parsed
        parsed[1].each do |k, v|
          return v.downcase if k == "charset"
        end
        if parsed[0].start_with?("text/") && @base_uri &&
           (@base_uri.is_a?(URI::HTTP) || @base_uri.is_a?(URI::HTTPS))
          return block_given? ? yield : "utf-8"
        end
      end
      block_given? ? yield : nil
    end

    def content_encoding
      v = @meta && @meta["content-encoding"]
      return [] unless v
      v.split(",").map { |e| e.strip.downcase }.reject { |e| e.empty? }
    end
  end

  class ResponseIO
    include Meta

    def initialize(io)
      @io = io
    end

    def read(*args)
      case args.length
      when 0 then @io.read
      when 1 then @io.read(args[0])
      else @io.read(args[0], args[1])
      end
    end

    def gets(*args)
      args.empty? ? @io.gets : @io.gets(args[0])
    end

    def readline(*args)
      args.empty? ? @io.readline : @io.readline(args[0])
    end

    def readlines(*args)
      args.empty? ? @io.readlines : @io.readlines(args[0])
    end

    def each(&block) = @io.each(&block)
    def each_line(&block) = @io.each_line(&block)
    def each_byte(&block) = @io.each_byte(&block)
    def each_char(&block) = @io.each_char(&block)
    def rewind = @io.rewind
    def pos = @io.pos
    def pos=(n)
      @io.pos = n
    end
    def tell = @io.tell
    def seek(offset, whence = IO::SEEK_SET) = @io.seek(offset, whence)
    def eof? = @io.eof?
    def eof = @io.eof?
    def size = @io.size
    def length = @io.length
    def string = @io.string
    def close = @io.close
    def closed? = @io.closed?
    def unlink = (@io.unlink if @io.is_a?(Tempfile))
    def path = (@io.is_a?(Tempfile) ? @io.path : nil)
    def binmode = @io.binmode
    def binmode? = @io.binmode?
    def set_encoding(*args) = @io.set_encoding(*args)
    def external_encoding = @io.external_encoding
    def internal_encoding = @io.internal_encoding
    def to_io = (@io.is_a?(Tempfile) ? @io.to_io : @io)
  end

  class MetaString < String
    include Meta

    def initialize(s = "")
      super(s.to_s)
    end
  end

  class Buffer
    StringMax = 10240

    def initialize
      @io = StringIO.new
      @size = 0
    end

    attr_reader :size

    def <<(str)
      return self if str.nil? || str.empty?
      @io << str
      @size += str.bytesize
      if @io.is_a?(StringIO) && @size > StringMax
        tf = Tempfile.new("open-uri")
        tf.binmode
        @io.rewind
        tf.write(@io.read)
        @io = tf
      end
      self
    end

    def io
      @io.rewind
      ResponseIO.new(@io)
    end
  end

  module OpenRead
    def open(*rest, &block)
      OpenURI.open_uri(self, *rest, &block)
    end

    def read(options = {})
      open(options) do |io|
        str = MetaString.new(io.read)
        OpenURI::Meta.init(str, io)
        str
      end
    end
  end

  def self.check_options(options)
    options.each_key do |k|
      next unless k.is_a?(Symbol)
      raise ArgumentError, "unrecognized option: #{k}" unless Options.include?(k)
    end
  end

  def self.scan_open_optional_arguments(*rest)
    options = nil
    if !rest.empty? && rest.last.is_a?(Hash)
      options = rest.pop
      check_options(options)
    end
    mode = nil
    perm = nil
    if !rest.empty?
      mode = rest.shift
      perm = rest.shift unless rest.empty?
    end
    raise ArgumentError, "extra arguments" unless rest.empty?
    [mode, perm, options || {}]
  end

  def self.redirectable?(uri1, uri2)
    s1 = uri1.scheme.to_s.downcase
    s2 = uri2.scheme.to_s.downcase
    return true if s1 == s2
    return true if s1 == "http" && (s2 == "https" || s2 == "ftp")
    false
  end

  def self.open_uri(name, *rest, &block)
    uri = name.is_a?(URI::Generic) ? name : URI.parse(name.to_s)
    mode, _perm, options = scan_open_optional_arguments(*rest)
    if mode && mode.is_a?(String) && !mode.empty? && mode[0] != "r"
      raise ArgumentError, "invalid access mode #{mode}"
    end
    io = open_loop(uri, options)
    if block
      begin
        yield io
      ensure
        io.close if io.respond_to?(:close) && (!io.respond_to?(:closed?) || !io.closed?)
        io.unlink if io.respond_to?(:unlink)
      end
    else
      io
    end
  end

  def self.open_loop(uri, options)
    redirect = options.key?(:redirect) ? options[:redirect] : true
    max_redirects = options.key?(:max_redirects) ? options[:max_redirects] : 5
    visited = {}
    redirects = 0
    current = uri

    loop do
      visited[current.to_s] = true
      io, loc = open_http(current, options)
      return io unless loc

      target = current.merge(loc)
      unless redirect
        raise HTTPRedirect.new(io.status.join(" "), io, target)
      end
      unless redirectable?(current, target)
        raise RuntimeError, "redirection forbidden: #{current} -> #{target}"
      end
      if visited.key?(target.to_s)
        raise RuntimeError, "HTTP redirection loop: #{target}"
      end
      redirects += 1
      if max_redirects && redirects > max_redirects
        raise TooManyRedirects.new("Too many redirects", io)
      end
      current = target
    end
  end

  def self.open_http(uri, options)
    unless uri.is_a?(URI::HTTP)
      raise ArgumentError, "unsupported URI scheme: #{uri.scheme}"
    end
    buf = Buffer.new
    http = Net::HTTP.new(uri.host, uri.port)
    if uri.is_a?(URI::HTTPS)
      http.use_ssl = true
      # (nil and false leave the default, which verifies, as CRuby's `|| VERIFY_PEER`)
      http.verify_mode = options[:ssl_verify_mode] if options[:ssl_verify_mode]
    end
    http.open_timeout = options[:open_timeout] if options.key?(:open_timeout)
    http.read_timeout = options[:read_timeout] if options.key?(:read_timeout)

    req_path = uri.request_uri
    req = Net::HTTP::Get.new(req_path)
    req["Accept"] = "*/*"
    options.each do |k, v|
      req[k] = v.to_s if k.is_a?(String)
    end
    if options[:http_basic_authentication]
      auth = options[:http_basic_authentication]
      req.basic_auth(auth[0], auth[1])
    end

    res = http.start { |h| h.request(req) }
    body = res.body || ""

    if options[:content_length_proc]
      cl = res["content-length"]
      options[:content_length_proc].call(cl ? cl.to_i : nil)
    end
    buf << body
    if options[:progress_proc]
      options[:progress_proc].call(buf.size)
    end

    io = buf.io
    OpenURI::Meta.init(io)
    io.base_uri = uri
    io.status = [res.code.to_s, res.message.to_s]
    res.to_hash.each do |k, vals|
      io.meta_add_field2(k, vals)
    end

    code = res.code.to_i
    if code >= 200 && code < 300
      return [io, nil]
    end
    if (code == 301 || code == 302 || code == 303 || code == 307 || code == 308) && res["location"]
      return [io, res["location"]]
    end
    raise HTTPError.new("#{res.code} #{res.message}", io)
  end
end

module URI
  class HTTP
    include OpenURI::OpenRead
  end

  def self.open(name, *rest, &block)
    if name.respond_to?(:open)
      name.open(*rest, &block)
    elsif name.is_a?(String) && /\A[A-Za-z][A-Za-z0-9+\-\.]*:/ =~ name
      OpenURI.open_uri(name, *rest, &block)
    else
      case rest.length
      when 0 then ::File.open(name, &block)
      when 1 then ::File.open(name, rest[0], &block)
      else ::File.open(name, rest[0], rest[1], &block)
      end
    end
  end
end
