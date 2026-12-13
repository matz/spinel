# fluxpinel_cruby.rb -- kernel/fluxpinel.rb under CRuby.
#
#   ruby -r ./kernel/fluxpinel_cruby.rb app.rb
#
# native_func gives each function of fluxpinel.rb the CRuby code that does what
# Fluxpinel does in the host build, so the same program runs under CRuby. Each
# load and eval has locals of its own, with main as self.

require "prism"

module FluxpinelCRuby
  # a new binding at the top level
  def self.fresh = TOPLEVEL_BINDING.eval("proc { binding }").call

  # Fluxpinel.session and Fluxpinel.feed (src/console.c): the same pieces,
  # replies and prompts, with one binding for the locals of the session. A
  # SystemExit closes the session, and feed answers nil from then on.
  class Session
    attr_reader :status

    def closed? = !@status.nil?

    def initialize
      @binding = FluxpinelCRuby.fresh
      @binding.local_variable_set(:_, nil)
      @buf = +""
      @line = 1
    end

    def feed(line)
      return nil if closed?
      @buf << line
      @buf << "\n" unless @buf.end_with?("\n")
      result = Prism.parse(@buf, filepath: "(console)", line: @line, scopes: [@binding.local_variables])
      state = Session.state(result, @buf)
      return "fx* " if state == :more
      piece = @buf
      first = @line
      @line += piece.count("\n")
      @buf = +""
      if state == :error
        e = result.errors.first
        return "(console):#{e.location.start_line}: #{e.message} (SyntaxError)\nfx> "
      end
      return "fx> " if piece == "\n"
      run(piece, first)
    end

    # the rule of fx_session_state
    def self.state(result, buf)
      return :done if result.errors.empty?
      n = buf.rstrip.bytesize
      more = result.errors.any? { |e| e.location.start_offset >= n || e.type.to_s =~ /_term(_|\z)|_eof\z/ }
      stray = result.errors.any? do |e|
        %i[unexpected_token_ignore expect_eol_after_statement].include?(e.type) && e.location.start_offset < n
      end
      more && !stray ? :more : :error
    end

    private

    def run(piece, first)
      v = @binding.eval(piece, "(console)", first)
      @binding.local_variable_set(:_, v)
      "=> #{v.inspect}\nfx> "
    rescue SystemExit => e
      @status = e.status
      nil
    rescue Exception => e
      "#{e.message} (#{e.class})\nfx> "
    end
  end

  # fluxpinel --console
  def self.console_stdin
    s = Session.new
    print "fx> "
    $stdout.flush
    while (line = $stdin.gets)
      reply = s.feed(line)
      break unless reply
      print reply
      $stdout.flush
    end
    exit(s.status) if s.closed?
    print "\n"
  end

  # A binding with the module as the lexical class and an object as self.
  # A String of module_eval sees the locals of its caller, so this method
  # has no local with a name that a program uses.
  def self.place(__fx_mod)
    __fx_mod.module_eval("proc { |__fx_self| __fx_self.instance_eval { binding } }")
  end

  # Fluxpinel.eval_with: the code runs in a binding with recv as self, the
  # module of the path scope as the lexical class, and the locals.
  def self.eval_with(recv, scope, src, names, values, path, line)
    place = FluxpinelCRuby.place(Object.const_get(scope)).call(recv)
    (names || []).zip(values || []) { |name, value| place.local_variable_set(name, value) }
    place.eval(src, path, line)
  end

  FUNCS = {
    "fx_api_load" => ->(path) { FluxpinelCRuby.fresh.eval(File.read(path), path) },
    "fx_api_eval" => ->(src) { FluxpinelCRuby.fresh.eval(src) },
    "fx_api_call" => ->(obj, name, args) { obj.public_send(name, *args) },
    # CRuby has the constant already
    "fx_api_constant" => ->(_mod, _name, value) { value },
    "fx_api_eval_with" => ->(*args) { FluxpinelCRuby.eval_with(*args) },
    "fx_api_session" => -> { Session.new },
    "fx_api_feed" => ->(session, line) { session.feed(line) }
  }.freeze
end

class Module
  def native_func(name, _args, _ret, cname)
    define_singleton_method(name, &FluxpinelCRuby::FUNCS.fetch(cname))
  end
end
