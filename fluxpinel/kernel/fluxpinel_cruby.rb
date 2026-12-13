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

  # Fluxpinel.eval_with: the code runs in a binding with recv as self, the
  # modules of the paths of scope as the lexical classes, and the locals.
  def self.eval_with(recv, scope, src, names, values, path, line)
    place = FluxpinelCRuby.place(scope.split).bind_call(recv)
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

# A method that answers a binding with its receiver as self, and with the
# modules of the paths as the lexical classes, the outermost first. A
# String of module_eval sees the locals and the lexical classes of its
# caller. So this method has no local with a name that a program uses, and
# it is at the top level, where Object is the one lexical class. The
# method is one of a new module, which binds to each object. Its body is a
# block of define_method, which keeps the lexical classes: a def of the
# code is a method of the last one, as a def in a method body is. A block
# of instance_eval gives such a def to the object alone.
def FluxpinelCRuby.place(__fx_paths)
  __fx_src = "::Module.new.tap { |__fx_m| __fx_m.define_method(:__fx_binding) { binding } }.instance_method(:__fx_binding)"
  __fx_paths.drop(1).reverse_each do |__fx_path|
    __fx_src = "::Object.const_get(#{__fx_path.inspect}).module_eval(#{__fx_src.inspect})"
  end
  Object.const_get(__fx_paths.first).module_eval(__fx_src)
end

class Module
  def native_func(name, _args, _ret, cname)
    define_singleton_method(name, &FluxpinelCRuby::FUNCS.fetch(cname))
  end
end
