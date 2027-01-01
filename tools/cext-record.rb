#!/usr/bin/env ruby
# Build-time tool only. No extension is executed by an ordinary spin build.
require "json"
require "open3"
require "tmpdir"
require "shellwords"

module CextRecord
  class Refusal < StandardError; end
  def self.sdk_root
    program = File.expand_path($PROGRAM_NAME)
    program = File.realpath(program) if File.file?(program)
    dir = File.dirname(program)
    candidates = [dir, File.dirname(dir), File.expand_path("..", __dir__)]
    candidates.each do |candidate|
      return candidate if File.file?(File.join(candidate, "include/ruby.h")) && File.file?(File.join(candidate, "tools/cext/recorder.c"))
    end
    File.expand_path("..", __dir__)
  end
  ROOT = sdk_root
  # The environment of a `make` run on an mkmf Makefile. A gmake parent's
  # MAKEFLAGS (its jobserver option) is an error to BSD make, the `make` of
  # the BSDs.
  MAKE_ENV = {"MAKEFLAGS" => nil, "MFLAGS" => nil, "MAKELEVEL" => nil}.freeze
  # Only deterministic libc helpers are allowed in this initial subset. In
  # particular getenv/environ, files, clocks, dynamic loading and process APIs
  # cannot be reached even through a local helper in Init.
  LIBC = %w[malloc calloc realloc free memcpy memmove memset memcmp strlen
            strcmp strncmp strcpy strncpy strcat strchr strrchr strstr
            __stack_chk_fail __stack_chk_guard __memcpy_chk __memmove_chk
            __memset_chk __strcpy_chk __strncpy_chk __strcat_chk
            __chkstk_darwin in6addr_any in6addr_loopback].freeze
  # nm's letters for a defined object: .data, .rodata, .bss, their small sections, common, a weak object
  DATA_TYPES = %w[D R B G S C V].freeze
  OUTLINE_ATOMICS = /\A__aarch64_(?:cas|swp|ld(?:add|clr|eor|set))(?:1|2|4|8|16)_(?:relax|acq|rel|acq_rel|sync)\z/
  # Optimizers substitute these for operations such as memcmp and memset.
  # Leave platform-specific names available to extension libraries elsewhere.
  LIBC_HELPERS = [
    *%w[bcmp bzero stpcpy __stpcpy_chk],
    *(%w[__bzero memset_pattern4 memset_pattern8 memset_pattern16] if RUBY_PLATFORM.include?("darwin")),
    *(%w[__memcmpeq mempcpy __mempcpy_chk] if RUBY_PLATFORM.include?("linux")),
  ].freeze
  # Match C tokens after preprocessing, not source-text strings/comments.
  TOKEN = /"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|[A-Za-z_][A-Za-z_0-9]*|(?:0[xX][0-9a-fA-F]+|[0-9]+)[uUlL]*|[^\s]/m
  module_function

  def command(*args)
    out, err, status = Open3.capture3(*args)
    raise Refusal, "#{File.basename(args[0])}: #{err.strip}" unless status.success?
    out
  end

  def c_string(tokens, api = "rb_intern")
    raise Refusal, "#{api}: method IDs must be literal C strings" unless !tokens.empty? && tokens.all? { |t| t.start_with?('"') }
    value = tokens.map do |t|
      t[1...-1].gsub(/\\(?:[0-7]{1,3}|x[0-9a-fA-F]+|.)/m) do |e|
        case e[1]
        when "0".."7" then e[1..].to_i(8).chr(Encoding::BINARY)
        when "x" then e[2..].to_i(16).chr(Encoding::BINARY)
        when '"', "\\", "?", "'" then e[1]
        when "n" then "\n"
        when "r" then "\r"
        when "t" then "\t"
        else raise Refusal, "#{api}: unsupported C string escape #{e}"
        end
      end
    end.join
    raise Refusal, "#{api}: only printable ASCII IDs are supported" unless value.bytes.all? { |b| (b >= 32 && b < 127) || (%w[rb_eval_string rb_eval_string_protect].include?(api) && [9, 10, 13].include?(b)) }
    value
  rescue RangeError
    raise Refusal, "#{api}: C string escape is out of byte range"
  end

  def source_only(text)
    selected = true
    text.lines.map do |line|
      if line =~ /^#\s+\d+\s+"([^"]+)"(.*)/
        file, flags = $1, $2
        selected = !flags.split.include?("3") && !File.expand_path(file).start_with?(File.join(ROOT, "include") + "/")
        nil
      elsif selected
        line
      end
    end.compact.join
  end

  def arguments(tokens, start)
    args = [[]]; depth = 0; i = start
    while i < tokens.length
      t = tokens[i]
      return [args, i] if t == ")" && depth == 0
      if t == "," && depth == 0
        args << []
      else
        depth += 1 if ["(", "[", "{"].include?(t)
        depth -= 1 if [")", "]", "}"].include?(t)
        args[-1] << t
      end
      i += 1
    end
    raise Refusal, "scanner: unterminated API call"
  end

  SCANNED = %w[rb_exc_new_str rb_class_new_instance_kw rb_intern rb_intern2 rb_funcall rb_funcallv rb_funcall_passing_block rb_apply rb_block_call
               rb_eval_string_protect
               rb_Integer rb_iv_get rb_iv_set rb_ivar_get rb_ivar_set rb_ivar_defined rb_const_get rb_const_get_at rb_eval_string
               rb_obj_dup rb_obj_clone
               rb_hash
               rb_path2class rb_str_append rb_str_buf_append rb_Float
               rb_str_to_str rb_String
               rb_str_format
               rb_str_scrub
               rb_to_symbol
               rb_range_values rb_range_beg_len
               rb_to_int rb_check_to_int
               rb_ary_each rb_struct_new sp_cext_struct_get].freeze
  # what the runtime sends for rb_check_funcall (lib/sp_cext_bridge.c): names, and lookups with their argument counts
  CHECKED = %w[name receiver message respond_to? respond_to_missing?].freeze
  CHECKED_STUBS = {
    "::Object === r && ::Kernel.instance_method(:singleton_methods).bind_call(r).include?(a0)\nrescue ::NoMethodError\nfalse" => 1,
    "::Object === r && ::Kernel.instance_method(:respond_to?).bind_call(r, a0, a1)" => 2,
    "::Module.instance_method(:method_defined?).bind_call(r, a0, a1) || ::Module.instance_method(:private_method_defined?).bind_call(r, a0, a1)" => 2,
    "::Module.instance_method(:ancestors).bind_call(r)" => 0,
    "r.method(:respond_to?).arity" => 0,
  }.freeze

  # What the C of an extension can hand back to Ruby (the manifest's "host"):
  # what it was handed, what it makes, what it looks up. The host is closed
  # (a value from the C is one of those) only where every function of Ruby's
  # C API the extension calls is on HOST_CLOSED_API: one that makes a builtin
  # value or an instance of a class the extension defines or was handed,
  # reads an argument or a container, defines, raises, or calls a method by
  # a literal name. A function on HOST_OPEN_API, or on neither list (a new
  # function of the API errs on the slow side), opens it: a value from the
  # C may then be anything. tools/cext-host-api-check.rb lists the
  # functions the headers declare that are on neither list.
  #
  # Two sources need no rule of their own. A function pointer the extension
  # hands to the API (a method, an rb_block_call or rb_ensure callback) is
  # its own C, whose calls of the API are among the symbols read here. A
  # library linked without its source cannot call the API: the import probe
  # links the extension's objects with the libraries alone, so a Ruby symbol
  # such a library referenced would be undefined there; what it makes
  # reaches Ruby only through the extension's own calls, which are on the
  # lists.
  HOST_CLOSED_API = %w[
    rb_absint_size rb_apply rb_array_const_ptr rb_ary_aref rb_ary_delete rb_ary_entry rb_ary_new rb_ary_new_capa rb_ary_new_from_args
    rb_alloc_tmp_buffer rb_alloc_tmp_buffer_with_count rb_free_tmp_buffer
    rb_ary_cat rb_hash_bulk_insert
    rb_any_to_s
    rb_absint_numwords
    rb_ary_new_from_values rb_ary_pop rb_ary_push rb_ary_store rb_ary_subseq rb_ascii8bit_encindex
    rb_ary_dup rb_ary_freeze rb_assoc_new
    rb_ary_resize rb_ary_delete_at
    rb_ary_shift rb_ary_unshift rb_ary_clear
    rb_ary_plus rb_ary_concat rb_ary_replace
    rb_ary_each rb_ary_includes
    rb_ary_reverse rb_ary_sort rb_ary_sort_bang
    rb_ascii8bit_encoding rb_big2ll rb_big2ull rb_block_call rb_block_given_p rb_block_proc rb_bug rb_check_type
    rb_frame_this_func
    rb_int2big rb_uint2big rb_big_norm rb_dbl2big rb_big2str
    rb_check_arity rb_need_block
    rb_class_superclass rb_mod_ancestors
    rb_check_typeddata rb_class2name rb_class_real rb_class_inherited_p rb_class_new_instance_kw rb_const_defined
    rb_const_defined_at
    rb_const_set
    rb_mod_name
    rb_str_to_inum rb_cstr_to_inum rb_cstr2inum
    rb_class_name rb_class_path
    rb_default_external_encoding rb_enc_default_external rb_enc_default_internal rb_filesystem_encoding rb_locale_encoding
    rb_each
    rb_cloexec_dup rb_cloexec_fcntl_dupfd rb_cloexec_open rb_fd_fix_cloexec
    rb_data_object_wrap rb_data_object_zalloc
    rb_data_typed_object_wrap rb_data_typed_object_zalloc rb_default_internal_encoding rb_define_alias
    rb_define_alloc_func rb_define_attr rb_define_class rb_define_class_id_under rb_define_class_under rb_define_const rb_define_method
    rb_define_module rb_define_module_id_under rb_define_module_function rb_define_module_under rb_define_private_method
    rb_define_protected_method rb_call_super rb_range_beg_len
    rb_enc_str_new_cstr rb_to_encoding
    rb_define_singleton_method rb_enc_associate rb_enc_associate_index rb_enc_check rb_enc_compatible rb_enc_codepoint_len rb_enc_find rb_enc_find_index
    rb_enc_from_encoding rb_enc_from_index rb_enc_get rb_enc_get_index rb_enc_interned_str rb_enc_interned_str_cstr
    rb_enc_mbcput rb_enc_strlen
    rb_enc_mbmaxlen rb_enc_name rb_enc_str_buf_cat rb_enc_str_coderange rb_enc_str_new rb_enc_to_index rb_ensure rb_error_arity
    rb_during_gc
    rb_exc_new rb_exc_new_cstr rb_exc_new_str rb_exc_raise rb_extend_object rb_ext_ractor_safe rb_fatal rb_fd_init rb_fd_isset rb_fd_max
    rb_external_str_new rb_external_str_new_cstr rb_external_str_new_with_enc rb_filesystem_str_new rb_filesystem_str_new_cstr
    rb_locale_str_new rb_locale_str_new_cstr
    rb_enc_mbminlen
    rb_enc_str_asciicompat_p rb_enc_str_asciionly_p
    rb_enc_raise rb_enc_sprintf
    rb_check_funcall
    rb_Float rb_big2dbl rb_float_value
    rb_fd_set rb_fd_term rb_float_new rb_funcall rb_funcallv rb_funcall_passing_block rb_gc_location rb_gc_mark rb_gc_mark_locations
    rb_gc rb_gc_mark_maybe rb_gc_mark_movable rb_gc_register_address rb_gc_register_mark_object rb_gc_start rb_gc_unregister_address
    rb_gc_adjust_memory_usage
    rb_extract_keywords rb_global_variable rb_hash_aref rb_hash_aset rb_hash_clear rb_hash_dup rb_hash_foreach rb_hash_freeze
    rb_hash
    rb_range_new rb_range_values
    rb_get_kwargs
    rb_hash_lookup rb_hash_lookup2 rb_hash_new rb_hash_new_capa rb_hash_size rb_hash_size_num
    rb_hash_update_by
    rb_id2name rb_include_module rb_prepend_module rb_integer_pack rb_integer_unpack
    rb_is_const_id rb_is_global_id rb_is_instance_id rb_is_class_id rb_is_local_id rb_is_attrset_id
    rb_hash_fetch rb_hash_delete
    rb_hash_set_ifnone
    rb_id2str rb_id2sym
    rb_cstr_to_dbl rb_str_to_dbl
    rb_intern rb_intern2 rb_io_path rb_isspace rb_iter_break rb_iter_break_value rb_ivar_defined rb_ivar_get rb_ivar_set
    rb_io_print
    rb_io_set_nonblock
    rb_isalnum rb_isalpha rb_isdigit rb_islower rb_isupper rb_isxdigit
    rb_io_check_closed rb_io_check_initialized
    rb_Integer rb_iv_get rb_iv_set rb_jump_tag rb_ll2inum rb_num2chr rb_num2dbl rb_num2int rb_num2ll rb_num2long
    rb_long2int
    rb_make_backtrace
    rb_name_error
    rb_nogvl
    rb_notimplement
    rb_rational_num rb_rational_den rb_complex_real rb_complex_imag
    rb_memerror
    rb_obj_dup rb_obj_clone
    rb_num2short rb_num2uint rb_num2ull rb_num2ulong rb_num2ushort rb_obj_alloc rb_obj_classname rb_obj_encoding rb_obj_freeze
    rb_check_frozen rb_error_frozen_object rb_error_frozen rb_io_taint_check
    rb_obj_is_instance_of rb_obj_is_proc
    rb_obj_frozen_p rb_obj_init_copy rb_obj_id rb_obj_is_kind_of rb_proc_arity rb_protect rb_raise rb_scan_args rb_set_errinfo rb_sprintf
    rb_obj_instance_variables
    rb_vsprintf rb_str_catf rb_str_vcatf
    rb_str_buf_new rb_str_cat rb_str_cat_cstr rb_str_concat rb_str_dup rb_str_encode rb_str_export rb_str_export_to_enc rb_str_freeze
    rb_str_tmp_new
    rb_str_conv_enc
    rb_str_encode_ospath rb_str_export_locale
    rb_str_strlen rb_str_length rb_str_offset
    rb_proc_new
    rb_str_intern rb_str_locktmp rb_str_modify rb_str_modify_expand rb_str_new rb_str_new_cstr rb_str_new_frozen rb_str_plus rb_str_to_interned_str
    rb_String rb_str_to_str
    rb_str_new_shared rb_str_new_static rb_str_subseq
    rb_str_inspect rb_str_dump
    rb_str_append rb_str_buf_append
    rb_str_cmp rb_str_equal
    rb_str_format
    rb_str_replace rb_str_resize rb_str_set_len rb_str_substr rb_str_unlocktmp rb_struct_define rb_struct_new rb_sym2str rb_sym_to_s rb_sys_fail
    rb_struct_alloc
    rb_str_scrub
    rb_sys_fail_str
    rb_syserr_new rb_syserr_new_str rb_syserr_fail rb_syserr_fail_str
    rb_str_times rb_str_split
    rb_eof_error rb_loaderror
    rb_to_symbol
    rb_thread_call_with_gvl
    rb_thread_call_without_gvl rb_thread_fd_select rb_type rb_typeddata_is_kind_of rb_ull2inum rb_undef_alloc_func rb_undef_method
    rb_to_int rb_check_to_int
    rb_time_num_new
    rb_tolower rb_toupper
    rb_time_nano_new rb_time_new rb_time_timespec_new rb_timespec_now
    rb_int2inum rb_uint2inum
    rb_Rational rb_complex_new
    rb_time_interval rb_time_timespec rb_time_timespec_interval rb_time_timeval
    rb_usascii_encindex rb_usascii_encoding rb_utf8_encindex rb_utf8_encoding rb_utf8_str_new rb_utf8_str_new_cstr
    rb_yield_splat rb_yield_block
    rb_usascii_str_new rb_usascii_str_new_cstr
    rb_category_warn rb_category_warning
    rb_thread_fd_writable rb_thread_wait_fd rb_wait_for_single_fd
    rb_warn rb_warning rb_yield rb_yield_values rb_yield_values2 ruby_strdup ruby_xcalloc ruby_xfree ruby_xmalloc
    ruby_scan_digits ruby_scan_hex ruby_scan_oct
    ruby_strtod
    ruby_malloc_size_overflow
    ruby_xmalloc2 ruby_xrealloc ruby_xrealloc2 sp_cext_allocv sp_cext_array_len sp_cext_check_convert sp_cext_convert_must
    sp_cext_coderange_clean_p
    sp_cext_data_ptr sp_cext_data_type sp_cext_enc_coderange sp_cext_fix2long sp_cext_flonum_p sp_cext_hash_size
    sp_cext_data_slot
    sp_cext_integer_sign sp_cext_integer_type_p sp_cext_no_layout sp_cext_obj_as_string sp_cext_obj_write
    sp_cext_memsize sp_cext_scan_digits
    sp_cext_obj_written sp_cext_special_const_p sp_cext_string_cstr sp_cext_string_len sp_cext_string_ptr
    sp_cext_struct_get sp_cext_to_str sp_st_bucket sp_st_murmur_finish sp_st_murmur_step sp_st_rebuild
  ].freeze
  # Each hands back a value the closed host does not hold: a constant or a
  # class by a name (rb_const_get and rb_path2class are closed for a literal
  # one, which the manifest lists in "paths"), the code of a string, a value
  # thrown or rescued wherever the program raised it, a new class, the class
  # of a value where the extension also allocates, an ID the extension computed.
  # rb_errinfo is closed by a rule of its own ("errinfo"): what it answers is
  # an exception a callback raised, which the program's raises make.
  HOST_OPEN_API = %w[
    rb_catch_obj rb_throw_obj
    rb_const_get rb_const_get_at rb_path2class rb_path_to_class rb_eval_string rb_set_end_proc rb_catch rb_throw rb_rescue rb_rescue2 rb_class_new
    rb_eval_string_protect
    rb_obj_class rb_sym2id sp_cext_scanned_sym2id rb_errinfo
    rb_define_class_id
  ].freeze
  # Types and function-pointer typedefs the headers declare with a parameter list
  HOST_API_TYPES = %w[rb_block_call_func rb_hash_update_func rb_unblock_function_t].freeze
  # A name without the @ is a hidden ivar (sqlite3's "-instances"): kept where
  # no Ruby code reads it, so it needs no stub.
  HIDDEN_IVAR = /\A-[A-Za-z_][A-Za-z_0-9]*\z/
  DYNAMIC_IDS = %w[rb_to_id rb_check_id].freeze
  # SYM2ID of a Symbol the program made: a call through that ID is sent as
  # Ruby sends a computed name, over the methods the program defines.
  SYMBOL_IDS = %w[SYM2ID sp_cext_scanned_sym2id rb_sym2id rb_frame_this_func].freeze

  OPERATOR_ID = /\A[-+*\/%<>!~^&|`]\z/

  # The operator a C character literal spells, escaped or not, else nil.
  def operator_id(token)
    return unless token.start_with?("'")
    char = c_string([%("#{token[1...-1]}")])
    char if char.match?(OPERATOR_ID)
  rescue Refusal
    nil
  end

  # (C keywords a declaration's type or name is never)
  C_KEYWORDS = %w[return sizeof case goto else do if while for switch break continue default typedef struct union enum
                  static extern const volatile register auto inline unsigned signed].freeze

  def scan(text)
    tokens = source_only(text).scan(TOKEN)
    names = []; arities = []; ivars = []; evals = []; constants = false; computed = false; interned = false; spread = false
    # a computed rb_intern that names the method of a spread send and nothing
    # else (nokogiri's XPath handlers): only the computed spread stub is needed,
    # not one __send__ per literal arity over every method of the program
    computed_spread = false; spread_ids = {}; spread_names = []
    # Which literal name a send of which arity can carry: a send's stubs are
    # made for the (name, arity) pairs the extension can reach, and only an
    # arity whose ID the scan cannot follow (open) takes every literal name,
    # as all of them did. A send names its method by a literal rb_intern, or
    # by a variable every assignment of which is one (nokogiri's id_* IDs).
    pairs = []; id_assigns = Hash.new { |h, k| h[k] = [] }; id_other = []; open_arities = []
    # Each token's function (a body whose `{` follows a `)` at the top
    # level), and the IDs a function declares itself (`ID name`): a variable
    # is keyed by its function where that declares it, so one function's
    # `ID name` and another's `char *name` are two variables (nokogiri's
    # gumbo.c), and by its name alone otherwise.
    func_of = Array.new(tokens.length); depth = 0; fid = nil; nfunc = 0; local_ids = Hash.new { |h, k| h[k] = {} }
    params = []
    unit = text.hash.to_s(36)
    tokens.each_with_index do |t, k|
      if t == "{"
        if depth == 0 && tokens[k-1] == ")" then fid = (nfunc += 1) end
        depth += 1
      elsif t == "}"
        depth -= 1 if depth > 0
        fid = nil if depth == 0
      end
      func_of[k] = fid
      # a local of the function: an identifier a type name or a `*` declares
      # (`ID name`, `xmlNodePtr parent;`, `char *name =`), and its parameters
      if fid && t =~ /\A[A-Za-z_]\w*\z/ && !C_KEYWORDS.include?(t) && [";", "=", ",", "[", ")"].include?(tokens[k+1]) &&
         (tokens[k-1] == "*" || (tokens[k-1] =~ /\A[A-Za-z_]\w*\z/ && !C_KEYWORDS.include?(tokens[k-1])))
        local_ids[fid][t] = true
      end
      if t == "{" && depth == 1 && fid && tokens[k-1] == ")"
        level = 0; j = k - 1
        while j >= 0
          level += 1 if tokens[j] == ")"; level -= 1 if tokens[j] == "("
          break if level == 0
          if tokens[j] =~ /\A[A-Za-z_]\w*\z/ && %w[, )].include?(tokens[j+1])
            local_ids[fid][tokens[j]] = true
            params << [fid, tokens[j]]
          end
          j -= 1
        end
      end
    end
    # (and a file's own static variable by its file: another file's
    # `parent` is another variable)
    statics = {}
    tokens.each_with_index do |t, k|
      next unless t == "static" && func_of[k].nil?
      # each name of the declaration (`static ID id_a, id_b;`), up to its `;`
      j = k + 1; names_here = []; skip = false
      while j < tokens.length && tokens[j] != ";"
        if tokens[j] == "(" || tokens[j] == "{" then skip = true; break end
        if tokens[j] == "="
          j += 1 while j < tokens.length && ![",", ";"].include?(tokens[j])
          next
        end
        names_here << tokens[j-1] if tokens[j] == "," && tokens[j-1] =~ /\A[A-Za-z_]\w*\z/
        j += 1
      end
      names_here << tokens[j-1] if !skip && tokens[j-1] =~ /\A[A-Za-z_]\w*\z/
      names_here.each { |nm| statics[nm] = true } unless skip
    end
    id_key = lambda do |var, k|
      f = func_of[k]
      if f && local_ids[f][var] then "#{unit}:#{f}:#{var}"
      elsif statics[var] then "#{unit}:#{var}"
      else var
      end
    end
    # a parameter holds what each caller passes (helper(obj, rb_intern("x"))):
    # an ID the scan does not follow
    params.each { |f, name| id_other << "#{unit}:#{f}:#{name}" }
    paths = []; host_open = []
    constructors = []
    tokens.each_with_index do |t, i|
      raise Refusal, "scanner: inline assembly is outside the recorder subset" if %w[asm __asm __asm__].include?(t)
      raise Refusal, "#{t}: runtime-computed method IDs are unsupported" if DYNAMIC_IDS.include?(t)
      computed = true if SYMBOL_IDS.include?(t)
      next unless SCANNED.include?(t) || t == "rb_check_funcall"
      raise Refusal, "#{t}: taking an API function address is outside the literal scanner subset" unless tokens[i+1] == "("
      args, = arguments(tokens, i+2)
      case t
      when "rb_exc_new_str"
        # StringValue in the bridge can send both calls.
        names.concat(%w[respond_to? to_str])
        arities.concat([0, 1])
        pairs.concat(%w[respond_to? to_str].product([0, 1]))
      when "rb_str_append", "rb_str_buf_append"
        names.concat(%w[respond_to? to_str])
        arities.concat([0, 1])
        pairs.concat(%w[respond_to? to_str].product([0, 1]))
      when "rb_str_format"   # (its format converts as rb_str_to_str does, its arguments as String#%'s)
        names.concat(%w[% to_str name receiver method method_defined? private_method_defined? message owner arity respond_to? respond_to_missing?])
        names << "singleton_methods"
        pairs << ["singleton_methods", 0]
        arities.concat([0, 1, 2])
        pairs.concat(%w[% to_str name receiver method method_defined? private_method_defined? message owner arity respond_to? respond_to_missing?].product([0, 1, 2]))
      when "rb_str_scrub"
        names.concat(%w[respond_to? to_str])
        arities.concat([0, 1])
        pairs.concat(%w[respond_to? to_str].product([0, 1]))
      when "rb_class_new_instance_kw"
        raise Refusal, "#{t}: expected a literal argument count" unless args.size == 4 && args[0].join.match?(/\A[0-9]+\z/)
        count = Integer(args[0].join, 10)
        raise Refusal, "#{t}: too many arguments" if count > 15
        constructors << count
      when "rb_intern", "rb_intern2"
        raise Refusal, "#{t}: invalid argument count" unless args.length == (t == "rb_intern2" ? 2 : 1)
        # An ID made of a name the C code has at run time is a computed one, as SYM2ID's is.
        # As the method of a spread send alone (nokogiri's XPath handlers) it takes the
        # computed spread stub; ID2SYM of it is a Symbol value, not a send.
        unless !args[0].empty? && args[0].all? { |a| a.start_with?('"') } && (t == "rb_intern" || args[1].length == 1 && args[1][0] =~ /\A[0-9]+\z/)
          interned = true
          if spread_ids[i]
            computed_spread = true
          elsif !(i >= 3 && tokens[i-3] == "VALUE" && tokens[i-2] == ")" && tokens[i-1] == "(")
            computed = true
          end
          next
        end
        value = c_string(args[0], t)
        if t == "rb_intern" && i >= 2 && tokens[i-1] == "=" && tokens[i-2] =~ /\A[A-Za-z_]\w*\z/ && tokens[i-3] != "="
          id_assigns[id_key.(tokens[i-2], i)] << value
        elsif t == "rb_intern" && i >= 4 && tokens[i-1] == "=" && tokens[i-2] == ")" && tokens[i-4] == "(" && tokens[i-3] =~ /\A[A-Za-z_]\w*\z/
          id_assigns[id_key.(tokens[i-3], i)] << value   # CONST_ID(var, "name")
        end
        if t == "rb_intern2"
          size = args[1]
          raise Refusal, "rb_intern2: length must be a nonnegative integer literal" unless size.length == 1 && size[0] =~ /\A[0-9]+\z/
          len = Integer(size[0], 10)
          raise Refusal, "rb_intern2: length exceeds string literal" if len > value.bytesize
          value = value.byteslice(0, len)
        end
        names << value
      when "rb_funcall", "rb_funcallv", "rb_check_funcall", "rb_funcall_passing_block", "rb_block_call"
        vector = %w[rb_funcallv rb_check_funcall rb_funcall_passing_block].include?(t)
        # A single-character operator ID can be written as a C character.
        Array(args[1]).filter_map { |token| operator_id(token) }.each { |id| names << id }
        a = args[2]
        # (a count a macro parenthesized: rb_class_new_instance's `(argc)`)
        a = a[1..-2] while a && a.length >= 3 && a[0] == "(" && a[-1] == ")"
        # rb_funcallv with a count it computes (sqlite3's aggregator hands on
        # what SQLite gave it) is a spread send: the stub takes the arguments
        # as one Array, as rb_apply's does
        if vector && args.length == 4 && !(a && a.length == 1 && a[0] =~ /\A[0-9]+\z/)
          # the method's ID argument starts at the token after the receiver's comma:
          # a literal name (rb_obj_call_init's initialize) needs its own spread
          # stub alone, a computed one the computed spread stub; any other ID
          # (one held in a variable) a spread stub for every literal name
          id_arg = args[1] || []
          if id_arg.length >= 4 && id_arg[0] == "rb_intern" && id_arg[1] == "(" && id_arg[-1] == ")" && id_arg[2..-2].all? { |a| a.start_with?('"') }
            spread_names << c_string(id_arg[2..-2])
          elsif !(id_arg[0] == "rb_intern")
            spread = true
          end
          if args[1] && args[1][0] == "rb_intern"
            depth = 0; j = i + 2
            while j < tokens.length
              depth += 1 if tokens[j] == "("; depth -= 1 if tokens[j] == ")"
              break if depth == 0 && tokens[j] == ","
              j += 1
            end
            spread_ids[j + 1] = true if tokens[j + 1] == "rb_intern"
          end
          next
        end
        raise Refusal, "#{t}: arity must be a nonnegative integer literal" unless a && a.length == 1 && a[0] =~ /\A[0-9]+\z/
        arity = Integer(a[0], 10)
        expected = t == "rb_funcall" ? 3 + arity : vector ? 4 : 6
        raise Refusal, "#{t}: argument count does not match literal arity" unless args.length == expected
        arities << arity
        id_arg = args[1] || []
        if id_arg.length >= 4 && id_arg[0] == "rb_intern" && id_arg[1] == "(" && id_arg[-1] == ")" && id_arg[2..-2].all? { |x| x.start_with?('"') }
          pairs << [c_string(id_arg[2..-2]), arity]
        elsif id_arg.length == 1 && (op = operator_id(id_arg[0]))
          pairs << [op, arity]   # an operator's ID as a C character ('+')
        elsif id_arg.length == 1 && id_arg[0] =~ /\A[A-Za-z_]\w*\z/
          pairs << [:var, id_key.(id_arg[0], i), arity]
        else
          open_arities << arity
        end
      when "rb_Integer"
        names.concat(%w[respond_to? to_int to_str to_i])
        arities.concat([0, 2])
        pairs.concat(%w[respond_to? to_int to_str to_i].product([0, 2]))
      when "rb_to_symbol"
        names.concat(%w[respond_to? to_str])
        arities.concat([0, 2])
        pairs.concat(%w[respond_to? to_str].product([0, 2]))
      when "rb_range_values", "rb_range_beg_len"   # (rb_range_beg_len reads the Range through rb_range_values)
        names.concat(%w[respond_to? begin end exclude_end?])
        arities.concat([0, 1])
        pairs.concat(%w[respond_to? begin end exclude_end?].product([0, 1]))
      when "rb_ary_each"
        names << "each"
        arities << 0
        pairs << ["each", 0]
      when "rb_Float"
        names.concat(%w[respond_to? to_f])
        arities.concat([0, 2])
        pairs.concat(%w[respond_to? to_f].product([0, 2]))
      when "rb_obj_dup", "rb_obj_clone"
        # The compiler retains initialize_dup and initialize_clone for these sends.
        names << (t == "rb_obj_dup" ? "dup" : "clone")
        arities << 0
        pairs << [names.last, 0]
      # the bridge's own sends: a Struct's `new` of its members, and RSTRUCT_GET's `[]`
      when "rb_struct_new"
        raise Refusal, "rb_struct_new: expected a class and its values" if args.empty?
        names << "new"
        arities << args.length - 1
        pairs << ["new", args.length - 1]
      when "sp_cext_struct_get"
        names << "[]"
        arities << 1
        pairs << ["[]", 1]
      when "rb_hash"
        names.concat(%w[hash respond_to? to_int message method_defined? private_method_defined? method arity])
        arities.concat([0, 1, 2])
        pairs.concat(%w[hash respond_to? to_int message method_defined? private_method_defined? method arity].product([0, 1, 2]))
      when "rb_apply"
        Array(args[1]).filter_map { |token| operator_id(token) }.each { |id| names << id }
        raise Refusal, "rb_apply: invalid argument count" unless args.length == 3
        spread = true
      when "rb_iv_get", "rb_iv_set"
        raise Refusal, "#{t}: invalid argument count" unless args.length == (t == "rb_iv_get" ? 2 : 3)
        name = c_string(args[1], t)
        ivars << name unless name.match?(HIDDEN_IVAR)
      when "rb_ivar_defined"
        raise Refusal, "rb_ivar_defined: invalid argument count" unless args.length == 2
        id = args[1]
        unless id.length == 4 && id[0] == "rb_intern" && id[1] == "(" && id[3] == ")" && c_string([id[2]], t).match?(HIDDEN_IVAR)
          raise Refusal, "rb_ivar_defined: only a literal hidden instance variable (rb_intern(\"-name\")) is supported"
        end
      when "rb_String", "rb_str_to_str"
        names.concat(%w[to_str name receiver method method_defined? private_method_defined? message owner arity respond_to? respond_to_missing?])
        names << "singleton_methods"
        pairs << ["singleton_methods", 0]
        names << "to_s" if t == "rb_String"
        arities.concat([0, 1, 2])
        conversion = %w[to_str name receiver method method_defined? private_method_defined? message owner arity respond_to? respond_to_missing?]
        conversion << "to_s" if t == "rb_String"
        pairs.concat(conversion.product([0, 1, 2]))
      when "rb_eval_string", "rb_eval_string_protect"
        expected = t == "rb_eval_string" ? 1 : 2
        raise Refusal, "#{t}: expected a literal string" unless args.length == expected
        evals << c_string(args[0], t)
      when "rb_const_get", "rb_const_get_at"
        constants = true
        # (by a literal name, `rb_intern("Racc")`, the host looks up that constant alone)
        id = args[1] || []
        if id.length == 4 && %w[rb_intern rb_intern_const].include?(id[0]) && id[1] == "(" && id[3] == ")" && id[2].start_with?('"')
          (paths << c_string([id[2]], t)) rescue host_open << "#{t} of a name outside the literal subset"
        else
          host_open << "#{t} of a computed name"
        end
      when "rb_to_int", "rb_check_to_int"
        names.concat(%w[__cext_respond_to? to_int])
        arities.concat([0, 1])
        pairs.concat(%w[__cext_respond_to? to_int].product([0, 1]))
      when "rb_path2class"
        raise Refusal, "rb_path2class: invalid argument count" unless args.length == 1
        if args[0].all? { |a| a.start_with?('"') }
          (paths << c_string(args[0], t)) rescue host_open << "rb_path2class of a path outside the literal subset"
        else
          host_open << "rb_path2class of a computed path"
        end
      end
    end
    # a variable assigned anything but a literal rb_intern (or whose address
    # is taken) holds an ID the scan cannot follow: its sends stay open
    ops = %w[= ! < > + - * / % & | ^]
    tokens.each_with_index do |t, i|
      if t == "&" && !(tokens[i-1] =~ /\A\w+\z/ || tokens[i-1] == ")" || tokens[i-1] == "]")
        j = i + 1
        j += 1 while tokens[j] == "("   # (`&(id)`)
        id_other << id_key.(tokens[j], i) if tokens[j] =~ /\A[A-Za-z_]\w*\z/
      end
      next unless t == "=" && tokens[i+1] != "=" && !ops.include?(tokens[i-1])
      lhs = tokens[i-1] == ")" && tokens[i-3] == "(" ? tokens[i-2] : tokens[i-1]
      next unless lhs =~ /\A[A-Za-z_]\w*\z/
      # (a member, `cur->parent = node`, is no variable; TOKEN reads `->` as two)
      at = tokens[i-1] == ")" ? i - 2 : i - 1
      next if tokens[at-1] == "." || (tokens[at-1] == ">" && tokens[at-2] == "-")
      # (the whole expression: `id = rb_intern("a") ? x : y` is no literal's)
      literal = tokens[i+1] == "rb_intern" && tokens[i+2] == "(" && tokens[i+3].to_s.start_with?('"') && tokens[i+4] == ")" &&
                [";", ",", ")"].include?(tokens[i+5])
      id_other << id_key.(lhs, i) unless literal
    end
    # ID-based ivar operations use the literal intern pool as well. Conservatively
    # include @name but keep class variable IDs (@@name) out of the ivar list.
    ivars.concat(names.select { |n| n.start_with?("@") && !n.start_with?("@@") })
    ivars.each do |name|
      raise Refusal, "invalid literal instance variable #{name.inspect}" unless name =~ /\A@[A-Za-z_][A-Za-z_0-9]*\z/
    end
    [names.uniq.sort, arities.uniq.sort,
     {"ivars" => ivars.uniq.sort, "evals" => evals.uniq.sort, "constant_reads" => constants, "computed_ids" => computed,
      "computed_interns" => (true if interned), "operator_ids" => (true if tokens.any? { |token| operator_id(token) }),
      "computed_spread" => (true if computed_spread), "spread_names" => (spread_names.uniq unless spread_names.empty?),
      "spread_sends" => spread, "constructors" => (constructors unless constructors.empty?),
      "pairs" => (pairs unless pairs.empty?), "id_assigns" => (id_assigns.transform_values(&:uniq) unless id_assigns.empty?),
      "id_other" => (id_other.uniq unless id_other.empty?), "open_arities" => (open_arities.uniq unless open_arities.empty?),
      "paths" => paths.uniq.sort, "host_open" => host_open.uniq.sort}.compact]
  end

  # Is the expression a literal name's ID, rb_intern("@x") or rb_intern2("@x", 2), as scan reads one?
  def literal_id?(tokens)
    tokens = tokens[1...-1] while tokens[0] == "(" && arguments(tokens, 1) == [[tokens[1...-1]], tokens.length - 1]
    return false unless %w[rb_intern rb_intern2].include?(tokens[0]) && tokens[1] == "("
    args, close = arguments(tokens, 2)
    close == tokens.length - 1 && args.length == (tokens[0] == "rb_intern2" ? 2 : 1) && !args[0].empty? &&
      args[0].all? { |a| a.start_with?('"') } &&
      (args.length == 1 || args[1].length == 1 && args[1][0].match?(/\A[0-9]+\z/))
  end

  # The variable tokens[..last] ends with, `id`, `s->id` or either in parentheses (RUBY_CONST_ID's `(id) = `,
  # `ID (id) = `), past a declaration's attributes (`ID id __attribute__((unused)) = `), or nil. Any other target in
  # parentheses (`_Generic(0, int: id, default: n) = `) may be each variable it names: these go to open
  def assigned_name(tokens, last, open)
    while last > 0 && tokens[last] == ")"
      first = last; depth = 0
      last.downto(0) do |i|
        depth += {")" => 1, "(" => -1}.fetch(tokens[i], 0)
        first = i
        break if depth == 0
      end
      unless first > 0 && %w[__attribute__ __attribute __asm__ __asm asm].include?(tokens[first-1])
        inner = tokens[first..last].reject { |t| ["(", ")"].include?(t) }
        return inner.last if inner.length.odd? && inner.each_with_index.all? { |t, i| i.odd? ? t == "." : t =~ /\A[A-Za-z_]/ }
        open.concat(inner.grep(/\A[A-Za-z_]/))
        return nil
      end
      last = first - 2
    end
    last >= 0 && tokens[last] =~ /\A[A-Za-z_]/ ? tokens[last] : nil
  end

  # The expression an assignment at tokens[start] gives, to the `;`, `,` or `)` that ends it
  def assigned_value(tokens, start)
    depth = 0
    (start...tokens.length).each do |i|
      t = tokens[i]
      return tokens[start...i] if depth == 0 && [";", ",", ")", "}"].include?(t)
      depth += 1 if ["(", "[", "{"].include?(t)
      depth -= 1 if [")", "]", "}"].include?(t)
    end
    tokens[start..]
  end

  # The IDs the ivar and constant calls take, by variable: [[used, "" for any other expression], [assigned a literal name],
  # [assigned, passed or declared as a parameter anything else]]. An ivar or a constant is reached through the stub of its literal name.
  # A struct's member is any other expression: a copy or an initializer of the struct assigns it without its name.
  def stub_ids(text)
    tokens = source_only(text).scan(/&&|\+\+|--|->|#{TOKEN}/).map { |t| t == "->" ? "." : t }
    used = []; literal = []; open = []
    identifier = /\A[A-Za-z_]/
    tokens.each_with_index do |t, i|
      if %w[rb_ivar_get rb_ivar_set rb_const_get rb_const_get_at].include?(t) && tokens[i+1] == "("
        id = arguments(tokens, i+2)[0][1] || []
        next if literal_id?(id)
        used << (id.length == 1 && id[0] =~ identifier ? id[0] : "")
      elsif t == "&"
        i += 1 while tokens[i+1] == "("
        open << tokens[i+1] if tokens[i+1] =~ identifier
      elsif t == "=" && i > 0 && tokens[i+1] != "=" && (name = assigned_name(tokens, i-1, open))
        value = assigned_value(tokens, i+1)
        next if value == ["0"]
        (literal_id?(value) ? literal : open) << name
      elsif t == "=" && i > 1 && (%w[+ - * / % & | ^].include?(tokens[i-1]) || %w[<< >>].include?(tokens[i-2, 2].join))
        name = assigned_name(tokens, i - (%w[< >].include?(tokens[i-1]) ? 3 : 2), open) and open << name
      elsif %w[++ --].include?(t)
        open.concat([i > 0 ? assigned_name(tokens, i-1, open) : nil, tokens[i+1..].find { |n| n != "(" }].grep(identifier))
      end
    end
    [used.uniq, literal.uniq, (open + parameter_names(tokens)).uniq]
  end

  # Every name a parameter list may declare, which holds what a caller gives, however the list is spelled: outside a
  # body each one in parentheses (`f(ID id __attribute__((unused)))`, `f(ID (id))`, `f(id) ID id;`), and in a body
  # those of a `(...) {` that no statement heads, a nested function's or a block's. A `sizeof(id)` declares nothing
  def parameter_names(tokens)
    names = []; groups = []; braces = 0; last = nil
    tokens.each_with_index do |t, i|
      case t
      when "(" then groups << i
      when ")" then last = [groups.pop || 0, i]
      when "{"
        if braces > 0 && last && last[1] == i - 1 && !%w[if for while switch].include?(tokens[last[0]-1])
          names.concat(tokens[last[0]..last[1]].grep(/\A[A-Za-z_]/))
        end
        braces += 1
      when "}" then braces -= 1 if braces > 0
      when /\A[A-Za-z_]/ then names << t if braces == 0 && !groups.empty? && !%w[sizeof _Alignof __alignof__].include?(tokens[groups.last-1])
      end
    end
    names
  end

  def write_atomic(path, bytes)
    temp = "#{path}.tmp.#{$$}"
    File.write(temp, bytes)
    File.rename(temp, path)
  ensure
    File.delete(temp) if temp && File.exist?(temp)
  end

  CXX = %w[.cc .cpp .cxx].freeze
  ASSEMBLY = %w[.S .s].freeze
  # Ruby's C API and the bridge's: an assembly source calling these would hide the call from the scanner.
  RUBY_API = /\A(?:rb_|ruby_|sp_|onig)/

  def assembly?(path)
    ASSEMBLY.include?(File.extname(path))
  end

  def source?(path)
    File.file?(path) && (File.extname(path) == '.c' || cxx?(path) || assembly?(path))
  end

  def cxx?(path)
    CXX.include?(File.extname(path))
  end

  # In the absence of CXX the configured driver selects C++ by filename.
  def cxx_compiler(compiler)
    named = Shellwords.split(ENV.fetch('CXX', ''))
    named.empty? ? compiler : named
  end

  def compile_with(compiler, path, flags)
    compiler = cxx_compiler(compiler) if cxx?(path)
    flags = flags.reject { |flag| flag.start_with?('-std=') } if cxx?(path) || assembly?(path)
    compiler + flags
  end

  def validate_flags(flags)
    safe = /\A(?:-(?:I|D|U).+|-std=(?:c|gnu)(?:89|90|9x|99|1x|11|17|18|2x|23)|-O[0-3sg]?|-g(?:gdb)?[0-3]?|-pipe|-pthread|-pedantic|-f(?:(?:un)?signed-char|(?:function|data)-sections|PIC|pic|no-common|no-fast-math|declspec|stack-protector-strong|stack-clash-protection|cf-protection(?:=(?:full|branch|return|none))?|(?:file|debug|macro)-prefix-map=.+|no-strict-aliasing|no-strict-overflow|wrapv|no-omit-frame-pointer|visibility=(?:hidden|default))|-W[A-Za-z0-9_=,.-]+)\z/
    raise Refusal, "unsupported C extension compiler flag" unless flags.all? { |flag| flag.match?(safe) }
    flags
  end

  # Rename undefined symbols in a recorder-only copy. Retained runtime
  # objects and their preprocessor decisions stay exactly as compiled.
  def redirect_imports(input, output, replacements)
    bytes=File.binread(input)
    if bytes.byteslice(0,4)=="\xcf\xfa\xed\xfe".b
      offset=32; symtab=nil
      bytes.byteslice(16,4).unpack1('V').times do
        kind,size=bytes.byteslice(offset,8).unpack('V2')
        symtab=offset if kind==2
        offset+=size
      end
      raise Refusal,'recorder object has no symbol table' unless symtab
      symbols,count,strings,length=bytes.byteslice(symtab+8,16).unpack('V4')
      names=bytes.byteslice(strings,length)
      count.times do |index|
        entry=symbols+index*16
        next unless bytes.getbyte(entry+4)&0x0e==0
        position=bytes.byteslice(entry,4).unpack1('V')
        name=names.byteslice(position..).split("\0",2).first
        replacement=replacements[name.delete_prefix('_')]
        next unless replacement
        bytes[entry,4]=[names.bytesize].pack('V')
        names << '_'+replacement+"\0"
      end
      bytes[symtab+16,8]=[bytes.bytesize,names.bytesize].pack('V2')
      bytes << names
    elsif bytes.byteslice(0,6)=="\x7fELF\x02\x01".b
      sections=bytes.byteslice(40,8).unpack1('Q<')
      size=bytes.byteslice(58,2).unpack1('v')
      count=bytes.byteslice(60,2).unpack1('v')
      count.times do |index|
        section=sections+index*size
        next unless bytes.byteslice(section+4,4).unpack1('V')==2
        strings_section=sections+bytes.byteslice(section+40,4).unpack1('V')*size
        strings=bytes.byteslice(strings_section+24,8).unpack1('Q<')
        length=bytes.byteslice(strings_section+32,8).unpack1('Q<')
        names=bytes.byteslice(strings,length)
        symbols=bytes.byteslice(section+24,8).unpack1('Q<')
        symbol_bytes=bytes.byteslice(section+32,8).unpack1('Q<')
        stride=bytes.byteslice(section+56,8).unpack1('Q<')
        (symbol_bytes/stride).times do |slot|
          entry=symbols+slot*stride
          next unless bytes.byteslice(entry+6,2).unpack1('v')==0
          position=bytes.byteslice(entry,4).unpack1('V')
          replacement=replacements[names.byteslice(position..).split("\0",2).first]
          next unless replacement
          bytes[entry,4]=[names.bytesize].pack('V');names << replacement+"\0"
        end
        bytes[strings_section+24,16]=[bytes.bytesize,names.bytesize].pack('Q<2')
        bytes << names
      end
    elsif bytes.byteslice(0,2)=="\x64\x86".b
      # x86-64 COFF (mingw-w64): 18-byte symbols, the string table right
      # after them, its first word its size. An undefined external has
      # section 0 and value 0 (a nonzero value is a common symbol), or is a
      # weak external (class 105, which nm lists as `w`): either is renamed,
      # as the ELF branch renames an undefined symbol of any binding, so a
      # weak import reaches the trap too rather than resolving to 0. A name
      # longer than 8 bytes is a zero word then its string table offset.
      symbols,count=bytes.byteslice(8,8).unpack('V2')
      strings=symbols+count*18
      length=bytes.byteslice(strings,4).unpack1('V')
      raise Refusal,'recorder object has data after its string table' unless strings+length==bytes.bytesize
      names=bytes.byteslice(strings,length)
      index=0
      while index<count
        entry=symbols+index*18
        value,section=bytes.byteslice(entry+8,6).unpack('Vv')
        storage,aux=bytes.byteslice(entry+16,2).unpack('C2')
        if section==0 && ((value==0 && storage==2) || storage==105)
          raw=bytes.byteslice(entry,8)
          name=raw.byteslice(0,4)=="\0\0\0\0".b ? names.byteslice(raw.byteslice(4,4).unpack1('V')..).split("\0",2).first : raw.split("\0",2).first
          replacement=replacements[name]
          if replacement
            bytes[entry,8]=[0,names.bytesize].pack('V2')
            names << replacement+"\0"
          end
        end
        index+=1+aux
      end
      names[0,4]=[names.bytesize].pack('V')
      bytes[strings,length]=names
    else
      raise Refusal,'native recorder imports require a little-endian ELF64, Mach-O64 or x86-64 COFF object'
    end
    File.binwrite(output,bytes)
  end

  def callable_symbols(tokens)
    names = []
    tokens.each_with_index do |token, index|
      names << token if tokens[index + 1] == '(' && token.match?(/\A[A-Za-z_][A-Za-z_0-9]*\z/)
      # glibc redirects some function declarations with an assembler name,
      # e.g. strerror_r(...) __asm__("" "__xpg_strerror_r"). A data
      # declaration, including a function pointer, has no function name
      # immediately before the balanced argument list.
      next unless %w[__asm__ __asm asm].include?(token) && tokens[index - 1] == ')'
      position = index - 2
      depth = 1
      while position >= 0 && depth > 0
        depth += 1 if tokens[position] == ')'
        depth -= 1 if tokens[position] == '('
        position -= 1
      end
      function = position >= 0 ? tokens[position] : ''
      next unless depth == 0 && names.include?(function) && !%w[__attribute__ __attribute].include?(function)
      next unless tokens[index + 1] == '('
      position = index + 2
      symbol = ''
      while position < tokens.length && tokens[position].match?(/\A"[A-Za-z_0-9]*"\z/)
        symbol += tokens[position][1...-1]
        position += 1
      end
      next unless tokens[position] == ')' && symbol.match?(/\A[A-Za-z_][A-Za-z_0-9]*\z/)
      symbol = symbol.delete_prefix('_') if RUBY_PLATFORM.include?('darwin')
      names << symbol
    end
    names
  end

  # Runs a program of the build's for ten seconds at most, and stops what it started with it.
  def run_bounded(program, out_path, err_path, label)
    pid = Process.spawn(*program, pgroup: true, in: File::NULL, out: out_path, err: err_path)
    wait = Thread.new { Process.waitpid2(pid)[1] }
    unless wait.join(10)
      begin
        Process.kill("KILL", -pid)
      rescue Errno::ESRCH
        # The child finished between the timeout and the signal.
      end
      wait.join
      raise Refusal, "#{label} exceeded 10 seconds"
    end
    wait.value
  end

  # `link` builds the import probe. Each name of `data` is the linked archive's own, and leads to no code but the
  # functions Init may call.
  def check_imported_data(dir, link, data, init_imports, darwin)
    program=File.join(dir,'import-probe')
    list=command('nm','-P',program)
    placed=list.lines.map(&:split).select { |_,type| DATA_TYPES.include?(type) }.map { |sym,| darwin ? sym.delete_prefix('_') : sym }
    invalid=data-placed
    raise Refusal,"#{invalid.sort.join(', ')}: imported native data is outside the recorder subset, unless a linked archive defines it" unless invalid.empty?
    scan=File.join(dir,'import-scan')
    source=File.join(dir,'import-scan.c')
    File.write(source,File.read(File.join(dir,'import-probe.c')).sub(/int main.*/m,"int sp_cext_import_scan(int, char **);\nint main(int argc, char **argv) { return imports[0]==0 ? 1 : sp_cext_import_scan(argc, argv); }\n"))
    probe=File.join(dir,'import-probe.c')
    command(*link.map { |arg| arg==probe ? source : arg },"#{ROOT}/tools/cext/import-scan.c",*(darwin ? [] : ['-ldl']),'-o',scan)
    symbols=File.join(dir,'import-scan.txt')
    File.write(symbols,command('nm','-P',scan))
    out=File.join(dir,'import-scan.out')
    err=File.join(dir,'import-scan.err')
    status=run_bounded([scan,scan,symbols,*data.map { |sym| darwin ? '_'+sym : sym }],out,err,'the scan of the imported data')
    raise Refusal,"the scan of the imported data failed: #{File.read(err).strip}" unless status.success?
    found=File.read(out).lines.map(&:chomp).uniq
    names=lambda { |kind| found.select { |line| line.start_with?(kind) }.map { |line| line[2..].to_s } }
    # init_imports lists functions: a shared library's data stays out, also by name.
    reached=names.call('f ')-init_imports+names.call('d ')
    reached << 'memory or code without a name' if found.include?('?')
    return if reached.empty?
    invalid=data & reached
    raise Refusal,"#{invalid.sort.join(', ')}: imported native data is outside the recorder subset, unless a linked archive defines it" unless invalid.empty?
    raise Refusal,"#{data.sort.join(', ')}: imported native data that leads to #{reached.sort.join(', ')} is outside the recorder subset; init_imports lists the functions Init may call"
  end

  def link_imports(compiler, dir, symbols, links)
    probe = File.join(dir, "import-probe.c")
    declarations = symbols.map { |symbol| "extern void #{symbol}(void);" }.join("\n")
    File.write(probe, declarations + "\nvoid (*volatile imports[])(void)={" + symbols.join(",") + "};\nint main(void){return imports[0]==0;}\n")
    command(*compiler, probe, *links, "-o", File.join(dir, "import-probe"))
  end

  # A missing weak hook must keep its null address when Init runs.
  def missing_weak?(compiler, dir, symbol, links)
    link_imports(compiler, dir, [symbol], links)
    false
  rescue Refusal => error
    raise unless error.message.include?(symbol)
    true
  end

  def record(name:, init:, sources:, output:, declarations: nil, object_archive: nil, cflags: [], cc: ENV.fetch("CC", "cc"), threaded: false, libs: nil, init_imports: [])
    raise Refusal, "invalid extension name" unless name =~ /\A[A-Za-z_][A-Za-z_0-9]*\z/
    raise Refusal, "invalid Init symbol" unless init =~ /\AInit_[A-Za-z_0-9]+\z/
    raise Refusal, "at least one C source is required" if sources.empty?
    paths = [output, declarations, object_archive].compact.map { |p| File.expand_path(p) }
    raise Refusal, "artifacts need distinct output paths" unless paths.uniq.length == paths.length
    compiler = Shellwords.split(cc)
    raise Refusal, "empty C compiler command" if compiler.empty?
    # Instrumentation/LTO obscure the import check; build the recorder from
    # ordinary objects. User flags cannot replace its header or compiler action.
    validate_flags(cflags)
    raise Refusal,'invalid native initializer import' unless init_imports.all? { |symbol| symbol.match?(/\A[A-Za-z_][A-Za-z_0-9]*\z/) }
    raise Refusal,'native initializer imports require explicit libraries' if !init_imports.empty? && (libs.nil? || libs.empty?)
    Dir.mktmpdir("spinel-cext-record-") do |dir|
      flags = ["-std=c11", "-O0", "-DSP_CEXT_RECORDER", "-I#{ROOT}/include", *cflags]
      flags += ["-DSP_THREADS", "-ftls-model=initial-exec"] if threaded
      objects = []; names = []; arities = []; ivars = []; evals = []; constant_reads = false; computed_ids = false; computed_interns = false; computed_spread = false; spread_names = []; spread_sends = false;
      send_pairs = []; id_assigns = Hash.new { |h, k| h[k] = [] }; id_other = []; open_arities = []; constructors = []; callable = []
      paths = []; host_open = []; ids_used = []; ids_literal = []; ids_open = []; cxx_ids = false; operators = false
      sources.each_with_index do |source, i|
        source = File.expand_path(source)
        raise Refusal, "missing C source #{source}" unless File.file?(source)
        obj = File.join(dir, "extension#{i}.o")
        compile = compile_with(compiler, source, flags)
        if assembly?(source)
          # Not scanned: machine code names no Ruby method, and nm below refuses one that calls Ruby's C API.
          command(*compile, "-c", source, "-o", obj)
          called = command("nm", "-u", "-P", obj).lines.map { |line| line.split.first.to_s }
          called = called.map { |sym| sym.delete_prefix("_") } if RUBY_PLATFORM.include?("darwin")
          ruby = called.grep(RUBY_API)
          raise Refusal, "#{File.basename(source)}: assembly calling #{ruby.sort.join(', ')} is outside the recorder subset" unless ruby.empty?
          objects << obj
          next
        end
        # mkmf compiles by local name. Keep __FILE__ the same in the scan and the retained object.
        # (ccache with a base_dir hands the compiler the path from the working directory)
        local = Dir.pwd == "/" ? "" : Dir.pwd + "/"
        compile += [source, source.delete_prefix(local)].uniq.map { |path| "-fmacro-prefix-map=#{File.dirname(path)}/=" }
        preprocessed=command(*compile,"-E",source)
        tokens=preprocessed.scan(TOKEN)
        callable.concat(callable_symbols(tokens))
        ids, argc, bridge = scan(preprocessed)
        names.concat(ids); arities.concat(argc)
        ivars.concat(bridge["ivars"]); evals.concat(bridge["evals"])
        constant_reads ||= bridge["constant_reads"]
        computed_ids ||= bridge["computed_ids"]
        computed_interns ||= bridge["computed_interns"]
        used, literal, open = stub_ids(preprocessed)
        # (in C++ a call, or a reference to it, may assign any variable unseen)
        cxx_ids ||= cxx?(source)
        ids_used.concat(used); ids_literal.concat(literal); ids_open.concat(open)
        operators ||= bridge["operator_ids"]
        computed_spread ||= bridge["computed_spread"]
        spread_names.concat(bridge.fetch("spread_names", []))
        send_pairs.concat(bridge.fetch("pairs", []))
        bridge.fetch("id_assigns", {}).each { |k, v| id_assigns[k].concat(v) }
        id_other.concat(bridge.fetch("id_other", []))
        # (in C++ a reference, `ID &target`, assigns a variable the scan does not see)
        id_other.concat(bridge.fetch("id_assigns", {}).keys) if cxx?(source)
        open_arities.concat(bridge.fetch("open_arities", []))
        constructors.concat(bridge.fetch("constructors", []))
        spread_sends ||= bridge["spread_sends"]
        paths.concat(bridge["paths"]); host_open.concat(bridge["host_open"])
        command(*compile, "-c", source, "-o", obj)
        objects << obj
      end
      # An ivar or a constant has a stub by its literal name alone, so a name interned at run time must not get to one.
      if computed_interns && !(ids_used - (cxx_ids ? [] : ids_literal - ids_open)).empty?
        raise Refusal, "rb_ivar_get/rb_ivar_set/rb_const_get: beside a computed rb_intern the ID must be a literal one, or in C a variable only literal ones are assigned to"
      end
      rec = File.join(dir, "recorder.o")
      command(*compiler, *flags, "-I#{ROOT}/tools/cext", "-c", "#{ROOT}/tools/cext/recorder.c", "-o", rec)
      # Cross-TU helpers are definitions of this extension, not imports. Parse
      # nm's portable format on Darwin and GNU binutils, stripping Darwin's
      # single ABI underscore only (not the C identifier's own underscore).
      darwin = RUBY_PLATFORM.include?("darwin")
      defined = []; undefined = []; own = []; required = []
      [rec, *objects].each do |obj|
        # Darwin's portable nm output labels weak imports U as well.
        weak = []
        if darwin && obj != rec && !libs.nil?
          weak = command("nm", "-gm", obj).lines.map { |line| line.split.last if line.include?("(undefined) weak external ") }.compact
        end
        command("nm", "-g", "-P", obj).lines.each do |line|
          sym, type, = line.split
          next unless sym && type
          type = "w" if type == "U" && weak.include?(sym)
          sym = sym.delete_prefix("_") if darwin
          if type == "U" || type == "w" || type == "v"
            required << sym if type == "U"
            undefined << sym unless obj == rec
          else
            defined << sym
            own << sym unless obj == rec
          end
        end
      end
      # (the GOT is the linker's: PIE code names it for a global another unit defines)
      unknown = (undefined.uniq - defined - LIBC - LIBC_HELPERS - %w[_GLOBAL_OFFSET_TABLE_]).grep_v(OUTLINE_ATOMICS)
      imports=[]; links=[]; weak_flags=[]; data=[]; record_objects=objects
      unless unknown.empty?
        raise Refusal, "#{unknown.sort.join(', ')}: external API is outside the deterministic recorder subset" if libs.nil?
        links=libs.map { |lib| lib.start_with?('-') || File.file?(lib) ? lib : '-l'+lib }
        missing = (unknown - required).select { |sym| missing_weak?(compiler, dir, sym, links) }
        unknown -= missing
        weak_flags = missing.map { |sym| "-Wl,-U,_#{sym}" } if darwin
        link_imports(compiler, dir, unknown, links) unless unknown.empty?
      end
      unless unknown.empty?
        # Data is no call the recorder could stand in for: Init reads it where the linked archive defines it. A name the
        # sources never call may also be a function, and one of a shared library is not the archive's: both refuse.
        data=unknown-callable
        # The functions Init may not call are left out of the recorder's link, which may then take the data from another
        # library than the program's: it is checked as each of the two finds it.
        [unknown,data|(unknown&init_imports)].uniq.each do |names|
          link_imports(compiler,dir,names,links)
          check_imported_data(dir,[*compiler,File.join(dir,'import-probe.c'),*links],data,init_imports,darwin)
        end unless data.empty?
        stub=File.join(dir,'imports.c')
        replacements={}
        (unknown-init_imports-data).each_with_index { |symbol,index| replacements[symbol]="sp_cext_native_import_#{index}" }
        record_objects=objects.each_with_index.map do |object,index|
          copy=File.join(dir,"record-extension#{index}.o")
          redirect_imports(object,copy,replacements);copy
        end
        File.write(stub,"#include \"recorder.h\"\n"+replacements.map { |symbol,replacement| "void #{replacement}(void){sp_cext_record_external(\"#{symbol}\");}" }.join("\n"))
        object=File.join(dir,'imports.o')
        command(*compiler,'-I'+ROOT+'/tools/cext','-c',stub,'-o',object)
        imports << object
      end
      main = File.join(dir, "main.c")
      File.write(main, "#include \"recorder.h\"\nvoid #{init}(void);\nint main(void) { sp_cext_record_begin(\"#{name}\"); #{init}(); sp_cext_record_finish(); return 0; }\n")
      exe = File.join(dir, "record")
      archive = File.join(dir, "libspinel_cext_rec.a")
      command("ar", "rcs", archive, rec)
      # Match the program's archive link so an unrelated object defining main stays out.
      recorded = File.join(dir, "recorded.a")
      command("ar", "rcs", recorded, *record_objects)
      command(*compiler, *flags, "-I#{ROOT}/tools/cext", main, recorded, *imports, archive, *(init_imports.empty? && data.empty? ? [] : links), *weak_flags, "-o", exe)
      # Files keep capture bounded by the child timeout without depending on
      # Open3's streaming API, which the self-hosted project tool does not have.
      out_path = File.join(dir, "events.jsonl")
      err_path = File.join(dir, "events.err")
      status = run_bounded([exe], out_path, err_path, "#{init}: recorder")
      unless status.success?
        message = File.read(err_path).strip
        message = "#{init}: recorder exited with #{status}" if message.empty?
        raise Refusal, message
      end
      events = File.readlines(out_path).map { |line| JSON.parse(line) }
      if undefined.include?("rb_each")
        names << "each"
        arities << 0
        send_pairs << ["each", 0]
      end
      # the pairs of name and arity the sends reach (a variable's, by what
      # every assignment of it names), and the arities left open
      funcall_pairs = []
      send_pairs.each do |pr|
        if pr[0] == :var
          var, arity = pr[1], pr[2]
          if id_assigns.key?(var) && !id_other.include?(var) then id_assigns[var].each { |n| funcall_pairs << [n, arity] }
          else open_arities << arity
          end
        else
          funcall_pairs << pr
        end
      end
      if undefined.include?("rb_check_funcall")
        names.concat(CHECKED)
        arities.push(0, 1, 2)
        funcall_pairs.concat(CHECKED.product([0, 1, 2]))
      end
      # An extension can register rb_io_print directly as a method.
      if undefined.include?("rb_io_print")
        names << "write"
        arities << 1
        funcall_pairs << ["write", 1]
      end
      manifest = {"version" => 1, "extension" => name, "init" => init,
                  "definitions" => events, "literal_ids" => names.uniq.sort,
                  "funcall_arities" => arities.uniq.sort,
                  "ivars" => ivars.uniq.sort, "evals" => evals.uniq.sort, "constant_reads" => constant_reads}
      manifest["end_proc"] = true if undefined.include?("rb_set_end_proc")
      manifest["link_flags"] = weak_flags unless weak_flags.empty?
      manifest["struct_alloc"] = true if undefined.include?("rb_struct_alloc")
      manifest["ivar_list"] = true if undefined.include?("rb_obj_instance_variables")
      manifest["object_allocation"] = true if undefined.include?("rb_obj_alloc")
      manifest["checked_sends"] = true if undefined.include?("rb_check_funcall")
      manifest["time_seconds"] = true if undefined.include?("rb_time_num_new")
      structs = events.select { _1["kind"] == "struct" }
      unless structs.empty?
        manifest["definitions"] = name_structs(events)
        manifest["literal_ids"] |= ["new", "[]"]
        manifest["funcall_arities"] |= [1, *structs.map { _1["members"].size }]
      end
      manifest["constructors"] = constructors.uniq.sort unless constructors.empty?
      manifest["computed_ids"] = true if computed_ids
      manifest["operator_ids"] = true if operators
      manifest["funcall_pairs"] = funcall_pairs.uniq.sort_by { |n, a| [n, a] }
      manifest["open_arities"] = open_arities.uniq.sort
      manifest["computed_spread"] = true if computed_spread
      manifest["spread_names"] = spread_names.uniq.sort if !spread_sends && !spread_names.empty?
      manifest["spread_sends"] = true if spread_sends
      # (the Ruby API the extension calls: what its own objects leave undefined, not what the recorder defines)
      manifest["host"] = host_facts(undefined.uniq - own, paths, host_open, computed_ids, constructors)
      ruby = render(manifest)
      if object_archive
        extension_archive = recorded
        unless record_objects.equal?(objects)
          extension_archive = File.join(dir, "extension.a")
          command("ar", "rcs", extension_archive, *objects)
        end
        write_atomic(object_archive, File.binread(extension_archive))
      end
      write_atomic(declarations, ruby) if declarations
      write_atomic(output, JSON.pretty_generate(manifest) + "\n")
      manifest
    end
  end

  # The manifest's "host" (HOST_CLOSED_API): "closed" where a value the C hands
  # back is one it was handed, made or looked up by a literal name, with the
  # reasons it is open otherwise; the literal constant paths it reads; and
  # "errinfo" where it hands on an exception a callback raised.
  def host_facts(imports, paths, reasons, computed_ids, constructors)
    api = imports.grep(RUBY_API)
    # (a builtin class or module object, rb_cObject, rb_eArgError: data, not a call)
    api = api.grep_v(/\Arb_[cem][A-Z]/)
    open = reasons.dup
    open << "a method ID the extension computed" if computed_ids
    allocates = api.include?("rb_obj_alloc") || api.include?("rb_class_new_instance_kw") || !constructors.empty?
    api.each do |sym|
      next if HOST_CLOSED_API.include?(sym)
      # (by a literal name, recorded in paths; a computed one is in reasons)
      next if %w[rb_const_get rb_const_get_at rb_path2class].include?(sym)
      next if sym == "rb_errinfo"
      # (the class of a value it holds, which opens only where it may also make an instance of that class)
      next if sym == "rb_obj_class" && !allocates
      open << (sym == "rb_obj_class" ? "rb_obj_class beside an allocation" : sym)
    end
    host = {"closed" => open.empty?}
    host["open"] = open.uniq.sort unless open.empty?
    host["paths"] = paths.uniq.sort unless paths.empty?
    host["errinfo"] = true if api.include?("rb_errinfo")
    host
  end

  # These internal declarations are artifacts for step 5, not runnable Ruby.
  # String arguments are escaped as Ruby literals; no source text is eval'ed.
  # A Struct takes the name of the first constant Init binds it to, as in CRuby: the declaration moves to that
  # constant's place, under that name, and keeps the generated one as the name the bridge asks for. The send
  # names rb_struct_new and RSTRUCT_GET use are declared with it.
  def name_structs(definitions)
    definitions.select { _1["kind"] == "struct" }.each do |struct|
      anonymous = struct["path"]
      struct["anonymous"] = anonymous
      at = definitions.index { _1["kind"] == "constant" && _1["value"] == {"type" => "reference", "value" => anonymous} }
      next unless at
      constant = definitions[at]
      struct["path"] = constant["owner"] == "Object" ? constant["name"] : "#{constant["owner"]}::#{constant["name"]}"
      struct["constant"] = true
      definitions[at] = struct
      definitions.delete_at(definitions.index { _1.equal?(struct) })
    end
    definitions
  end

  def render(manifest)
    # (the host's facts, host_facts, ride the extension's own declaration: a line of their own would be a
    # statement of the program)
    host = manifest.fetch("host", {})
    facts = host.empty? ? "" : ", #{!!host['closed']}, #{!!host['errinfo']}" + host.fetch("paths", []).map { ", #{_1.dump}" }.join
    lines = ["# Generated C extension declarations (compiler bridge required).",
             "__cext_extension(#{manifest['extension'].dump}, #{manifest['init'].dump}, 1#{facts})"]
    manifest["definitions"].each do |d|
      args = case d["kind"]
             when "class" then [d["path"], d["superclass"]]
             when "module" then [d["path"]]
             when "struct" then [d["path"], d["anonymous"], !!d["constant"], *d["members"]]
             when "reference" then [d["path"]]
             when "method" then d.values_at("owner", "name", "scope", "visibility", "arity", "function")
             when "allocator" then d.values_at("owner", "function")
             when "alias" then d.values_at("owner", "name", "original")
             when "attribute" then d.values_at("owner", "name", "read", "write")
             when "include", "prepend", "extend" then d.values_at("owner", "module")
             when "undef_method" then d.values_at("owner", "name")
             when "undef_allocator" then [d["owner"]]
             when "constant"
               v = d.fetch("value")
               [d["owner"], d["name"], v["type"], v["type"] == "string" ? v["hex"] : v["value"], v["object"], v["frozen"]]
             else raise Refusal, "unknown manifest definition #{d['kind']}"
             end
      literal = args.map { |a| a.is_a?(String) ? a.dump : a.inspect }.join(", ")
      lines << "__cext_#{d['kind']}(#{literal})"
    end
    lines << "__cext_operator_ids()" if manifest["operator_ids"]
    manifest["literal_ids"].each { |id| lines << "__cext_literal_id(#{id.dump})" }
    manifest["funcall_arities"].each { |arity| lines << "__cext_funcall_arity(#{arity})" }
    manifest.fetch("ivars", []).each { |ivar| lines << "__cext_ivar(#{ivar.dump})" }
    manifest.fetch("evals", []).each { |code| lines << "__cext_eval(#{code.dump})" }
    lines << "__cext_constant_reads()" if manifest["constant_reads"]
    manifest["literal_ids"].each do |name|
      next if name.start_with?("@") || name.match?(HIDDEN_IVAR)
      # the arities a send of this name is made with, and the open ones
      # (every arity, from a manifest that does not pair them)
      # (a name a spread send carries -- rb_obj_call_init's initialize, with
      # the C method's own count -- keeps a stub for every arity besides its
      # spread stub, which reaches a subclass's inherited method less surely)
      stub_arities = if manifest.key?("funcall_pairs") && !manifest.fetch("spread_names", []).include?(name)
        (manifest["funcall_pairs"].select { |n, _| n == name }.map { |_, a| a } + manifest.fetch("open_arities", [])).uniq.sort
      else
        manifest["funcall_arities"]
      end
      stub_arities.each { |arity| lines << "__cext_stub(0, #{name.dump}, #{arity})" }
      if manifest["constant_reads"] && name =~ /\A[A-Z][A-Za-z_0-9]*\z/
        lines << "__cext_stub(3, #{name.dump}, 0)"
      end
    end
    lines << '__cext_stub(10, "instance_variables", 0)' if manifest["ivar_list"]
    # Keep the class-value allocation path reachable even for a class only C builds.
    lines << '__cext_stub(4, "at_exit(&block)", 0)' if manifest["end_proc"]
    CHECKED_STUBS.each { |code, argc| lines << "__cext_stub(4, #{code.dump}, #{argc})" } if manifest["checked_sends"]
    lines << '__cext_stub(9, "allocate", 0)' if manifest["object_allocation"]
    lines << '__cext_stub(0, "*", 1)' if manifest["time_seconds"] && !lines.include?('__cext_stub(0, "*", 1)')
    manifest.fetch("ivars", []).each do |name|
      lines << "__cext_stub(1, #{name.dump}, 0)"
      lines << "__cext_stub(2, #{name.dump}, 1)"
    end
    manifest.fetch("evals", []).each { |code| lines << "__cext_stub(4, #{code.dump}, 0)" }
    manifest.fetch("constructors", []).each do |arity|
      lines << "__cext_stub(8, \"new\", #{arity})" if arity.positive?
      lines << "__cext_stub(0, \"new\", #{arity})" unless lines.include?("__cext_stub(0, \"new\", #{arity})")
    end
    lines << '__cext_stub(11, "new", 1)' if manifest["struct_alloc"]
    if manifest["spread_sends"]
      manifest["literal_ids"].each do |name|
        next if name.start_with?("@") || name.match?(HIDDEN_IVAR)
        lines << "__cext_stub(6, #{name.dump}, 1)"
      end
    else
      manifest.fetch("spread_names", []).each { |name| lines << "__cext_stub(6, #{name.dump}, 1)" }
    end
    if manifest["computed_ids"]
      # (the arities a send of an ID the scan cannot follow is made with)
      computed_arities = manifest.key?("funcall_pairs") ? manifest.fetch("open_arities", []) : manifest["funcall_arities"]
      computed_arities.each { |arity| lines << "__cext_stub(5, \"\", #{arity})" }
    end
    # (a spread send of a computed name, beside other computed sends or alone)
    lines << "__cext_stub(7, \"\", 1)" if manifest["computed_spread"] || (manifest["computed_ids"] && manifest["spread_sends"])
    lines.join("\n") + "\n"
  end

  def main(args)
    options = {sources: [], cflags: []}
    until args.empty?
      arg = args.shift
      key = {"--name" => :name, "--init" => :init, "--output" => :output, "--cc" => :cc, "--declarations" => :declarations, "--object-archive" => :object_archive, "--cflag" => :cflags}[arg]
      if key
        value = args.shift or raise Refusal, "#{arg} requires a value"
        key == :cflags ? options[key] << value : options[key] = value
      elsif arg.start_with?("-")
        raise Refusal, "unknown option #{arg}"
      else
        options[:sources] << arg
      end
    end
    raise Refusal, "usage: ruby tools/cext-record.rb --name X --init Init_X --output manifest.json [--cflag -Ipath] source.c..." unless [:name, :init, :output].all? { |k| options[k] }
    record(**options)
  rescue Refusal, SystemCallError, JSON::ParserError => e
    warn "spinel cext: #{options[:name]}: #{e.message}"
    2
  else
    0
  end
end
exit CextRecord.main(ARGV) if $PROGRAM_NAME == __FILE__
