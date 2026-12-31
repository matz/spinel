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
  # blk is the block of the binding (Fluxpinel.eval_with_block).
  def self.eval_with(recv, scope, src, names, values, path, line, blk = nil)
    paths = scope.split
    place = blk ? FluxpinelCRuby.place_with_block(recv, paths, blk) : FluxpinelCRuby.place(paths).bind_call(recv)
    (names || []).zip(values || []) { |name, value| place.local_variable_set(name, value) }
    place.eval(src, path, line)
  end

  # A method of a new module with the block as its body. A method of a
  # module binds to each object.
  def self.method_of(&body)
    mod = Module.new
    mod.define_method(:fluxpinel_place, &body)
    mod.instance_method(:fluxpinel_place)
  end

  # The binding of a place that has a block. A block of define_method has
  # no block for a yield, so the binding comes from a def: a singleton
  # method of recv, which the innermost String defines and this method
  # removes. Such a def keeps the lexical classes too. recv must take a
  # singleton method: no Integer, no Symbol, no frozen object.
  def self.place_with_block(recv, paths, blk)
    Thread.current.thread_variable_set(:fluxpinel_recv, recv)
    src = "def (::Thread.current.thread_variable_get(:fluxpinel_recv)).fluxpinel_place = binding"
    paths.drop(1).reverse_each do |path|
      src = "::Object.const_get(#{path.inspect}).module_eval(#{src.inspect})"
    end
    Thread.current.thread_variable_set(:fluxpinel_place, [Object.const_get(paths.first), src])
    FluxpinelCRuby.place_eval
    begin
      recv.fluxpinel_place(&blk)
    ensure
      recv.singleton_class.send(:remove_method, :fluxpinel_place)
    end
  end

  FUNCS = {
    "fx_api_load" => ->(path) { FluxpinelCRuby.fresh.eval(File.read(path), path) },
    "fx_api_eval" => ->(src) { FluxpinelCRuby.fresh.eval(src) },
    "fx_api_call" => ->(obj, name, args) { obj.public_send(name, *args) },
    # CRuby has each method itself: no method is one of Fluxpinel alone
    "fx_api_defines" => ->(_obj, _name) { false },
    # CRuby has the constant already
    "fx_api_constant" => ->(_mod, _name, value) { value },
    "fx_api_eval_with" => ->(*args) { FluxpinelCRuby.eval_with(*args) },
    "fx_api_eval_with_block" => ->(*args) { FluxpinelCRuby.eval_with(*args) },
    "fx_api_session" => -> { Session.new },
    "fx_api_feed" => ->(session, line) { session.feed(line) }
  }.freeze
end

# A method that answers a binding with its receiver as self, and with the
# modules of the paths as the lexical classes, the outermost first: a
# String of module_eval for each path, one in the other. The method is
# one of a new module, which binds to each object (method_of). Its body is
# the block of the innermost String, and a block of define_method keeps
# the lexical classes: a def of the code is a method of the last one, as
# a def in a method body is. A block of instance_eval gives such a def to
# the object alone.
def FluxpinelCRuby.place(paths)
  src = "::FluxpinelCRuby.method_of { binding }"
  paths.drop(1).reverse_each do |path|
    src = "::Object.const_get(#{path.inspect}).module_eval(#{src.inspect})"
  end
  Thread.current.thread_variable_set(:fluxpinel_place, [Object.const_get(paths.first), src])
  FluxpinelCRuby.place_eval
end

# The module_eval of the outermost String of a place. A String of
# module_eval sees the locals and the lexical classes of its caller, and
# the binding of the place has them too. So this method has no local and
# no parameter, and it is at the top level, where Object is the one
# lexical class.
def FluxpinelCRuby.place_eval
  ::Thread.current.thread_variable_get(:fluxpinel_place)[0].module_eval(::Thread.current.thread_variable_get(:fluxpinel_place)[1])
end

class Module
  def native_func(name, _args, _ret, cname)
    define_singleton_method(name, &FluxpinelCRuby::FUNCS.fetch(cname))
  end
end
