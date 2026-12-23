# sqlite3/sqlite3_native.rb -- the native methods of the sqlite3 package, in
# Ruby over FFI. Fluxpinel loads no C extension, so `require "sqlite3"` gets
# this file in place of the declarations of the package.
#
# Two differences from the extension: the collector does not close a database
# or a statement that is never closed, and a writable connection inherited
# through fork is dropped with its file descriptor open.

module SQLite3
  module Native # :nodoc:
    native_func :malloc, [:int], :int, "sp_ffi_malloc"
    native_func :calloc, [:int], :int, "sp_ffi_calloc"
    native_func :free, [:int], :void, "sp_ffi_free"
    native_func :strlen, [:int], :int, "sp_ffi_strlen"
    native_func :read_bytes, [:int, :int], :cbinstr, "sp_ffi_read_bytes"
    native_func :write_bytes, [:int, :string, :int, :int], :void, "sp_ffi_write_bytes"
    native_func :get_int, [:int, :int], :int, "sp_ffi_get_int"
    native_func :put_int, [:int, :int, :int], :void, "sp_ffi_put_int"

    ffi_lib "sqlite3"

    # A pointer is a :long: the address, with 0 for NULL.
    ffi_callback :busy_callback, [:long, :int], :int
    ffi_callback :progress_callback, [:long], :int
    ffi_callback :trace_callback, [:long, :str], :void
    ffi_callback :auth_callback, [:long, :int, :str, :str, :str, :str], :int
    ffi_callback :collation_callback, [:long, :int, :long, :int, :long], :int
    ffi_callback :function_callback, [:long, :int, :long], :void
    ffi_callback :final_callback, [:long], :void

    ffi_func :sqlite3_initialize, [], :int
    ffi_func :sqlite3_libversion, [], :str
    ffi_func :sqlite3_libversion_number, [], :int
    ffi_func :sqlite3_threadsafe, [], :int
    ffi_func :sqlite3_status, [:int, :long, :long, :int], :int
    ffi_func :sqlite3_complete, [:str], :int

    ffi_func :sqlite3_open_v2, [:str, :long, :int, :str], :int
    ffi_func :sqlite3_close_v2, [:long], :int
    ffi_func :sqlite3_errmsg, [:long], :str
    ffi_func :sqlite3_errcode, [:long], :int
    ffi_func :sqlite3_error_offset, [:long], :int
    ffi_func :sqlite3_extended_result_codes, [:long, :int], :int
    ffi_func :sqlite3_changes, [:long], :int
    ffi_func :sqlite3_total_changes, [:long], :int
    ffi_func :sqlite3_last_insert_rowid, [:long], :int64
    ffi_func :sqlite3_get_autocommit, [:long], :int
    ffi_func :sqlite3_interrupt, [:long], :void
    ffi_func :sqlite3_busy_timeout, [:long, :int], :int
    ffi_func :sqlite3_busy_handler, [:long, :busy_callback, :long], :int
    ffi_func :sqlite3_progress_handler, [:long, :int, :progress_callback, :long], :void
    ffi_func :sqlite3_trace, [:long, :trace_callback, :long], :long
    ffi_func :sqlite3_set_authorizer, [:long, :auth_callback, :long], :int
    ffi_func :sqlite3_create_collation, [:long, :str, :int, :long, :collation_callback], :int
    ffi_func :sqlite3_create_function,
      [:long, :str, :int, :int, :long, :function_callback, :function_callback, :final_callback], :int
    ffi_func :sqlite3_db_filename, [:long, :str], :str
    # sqlite3_db_config is variadic. The unused arguments fill the registers,
    # so on arm64 macOS the last two land on the stack, where a variadic
    # callee reads them.
    ffi_func :sqlite3_db_config, [:long, :long, :long, :long, :long, :long, :long, :long, :long, :long], :int

    ffi_func :sqlite3_prepare_v2, [:long, :long, :int, :long, :long], :int
    ffi_func :sqlite3_finalize, [:long], :int
    ffi_func :sqlite3_step, [:long], :int
    ffi_func :sqlite3_reset, [:long], :int
    ffi_func :sqlite3_clear_bindings, [:long], :int
    ffi_func :sqlite3_db_handle, [:long], :long
    ffi_func :sqlite3_sql, [:long], :str
    ffi_func :sqlite3_expanded_sql, [:long], :long
    ffi_func :sqlite3_free, [:long], :void
    ffi_func :sqlite3_stmt_status, [:long, :int, :int], :int
    ffi_func :sqlite3_bind_parameter_index, [:long, :str], :int
    ffi_func :sqlite3_bind_parameter_count, [:long], :int
    ffi_func :sqlite3_bind_parameter_name, [:long, :int], :str
    ffi_func :sqlite3_bind_null, [:long, :int], :int
    ffi_func :sqlite3_bind_int64, [:long, :int, :int64], :int
    ffi_func :sqlite3_bind_double, [:long, :int, :double], :int
    ffi_func :sqlite3_bind_text, [:long, :int, :binstr, :int, :long], :int
    ffi_func :sqlite3_bind_blob, [:long, :int, :binstr, :int, :long], :int
    ffi_func :sqlite3_column_count, [:long], :int
    ffi_func :sqlite3_column_name, [:long, :int], :str
    ffi_func :sqlite3_column_decltype, [:long, :int], :str
    ffi_func :sqlite3_column_database_name, [:long, :int], :str
    ffi_func :sqlite3_column_type, [:long, :int], :int
    ffi_func :sqlite3_column_int64, [:long, :int], :int64
    ffi_func :sqlite3_column_double, [:long, :int], :double
    ffi_func :sqlite3_column_text, [:long, :int], :long
    ffi_func :sqlite3_column_blob, [:long, :int], :long
    ffi_func :sqlite3_column_bytes, [:long, :int], :int

    ffi_func :sqlite3_value_type, [:long], :int
    ffi_func :sqlite3_value_int64, [:long], :int64
    ffi_func :sqlite3_value_double, [:long], :double
    ffi_func :sqlite3_value_text, [:long], :long
    ffi_func :sqlite3_value_blob, [:long], :long
    ffi_func :sqlite3_value_bytes, [:long], :int
    ffi_func :sqlite3_aggregate_context, [:long, :int], :long
    ffi_func :sqlite3_result_null, [:long], :void
    ffi_func :sqlite3_result_int64, [:long, :int64], :void
    ffi_func :sqlite3_result_double, [:long, :double], :void
    ffi_func :sqlite3_result_text, [:long, :binstr, :int, :long], :void
    ffi_func :sqlite3_result_blob, [:long, :binstr, :int, :long], :void
    ffi_func :sqlite3_result_error, [:long, :str, :int], :void

    ffi_func :sqlite3_backup_init, [:long, :str, :long, :str], :long
    ffi_func :sqlite3_backup_step, [:long, :int], :int
    ffi_func :sqlite3_backup_finish, [:long], :int
    ffi_func :sqlite3_backup_remaining, [:long], :int
    ffi_func :sqlite3_backup_pagecount, [:long], :int

    INT32 = 5
    INT64 = 7
    TRANSIENT = -1
    INT64_RANGE = (-(1 << 63)..(1 << 63) - 1)

    ROW = 100
    DONE = 101

    DBCONFIG_DQS_DML = 1013
    DBCONFIG_DQS_DDL = 1014

    EXCEPTIONS = {
      1 => :SQLException, 2 => :InternalException, 3 => :PermissionException, 4 => :AbortException,
      5 => :BusyException, 6 => :LockedException, 7 => :MemoryException, 8 => :ReadOnlyException,
      9 => :InterruptException, 10 => :IOException, 11 => :CorruptException, 12 => :NotFoundException,
      13 => :FullException, 14 => :CantOpenException, 15 => :ProtocolException, 16 => :EmptyException,
      17 => :SchemaChangedException, 18 => :TooBigException, 19 => :ConstraintException,
      20 => :MismatchException, 21 => :MisuseException, 22 => :UnsupportedException,
      23 => :AuthorizationException, 24 => :FormatException, 25 => :RangeException,
      26 => :NotADatabaseException,
    }.freeze

    class << self
      def check(db, status, sql = nil)
        # the lower 8 bits: extended result codes keep the primary code there
        return if status & 0xff == 0

        exception = SQLite3.const_get(EXCEPTIONS.fetch(status & 0xff, :Exception)).new(sqlite3_errmsg(db))
        exception.instance_variable_set(:@code, status)
        if sql
          exception.instance_variable_set(:@sql, sql)
          exception.instance_variable_set(:@sql_offset, sqlite3_error_offset(db))
        end
        raise exception
      end

      def text(address, bytes)
        read_bytes(address, bytes).force_encoding(Encoding::UTF_8).freeze
      end

      def blob?(string)
        string.is_a?(Blob) || string.encoding == Encoding::BINARY
      end

      def value(address)
        case sqlite3_value_type(address)
        when 1 then sqlite3_value_int64(address)
        when 2 then sqlite3_value_double(address)
        when 3
          pointer = sqlite3_value_text(address)
          text(pointer, sqlite3_value_bytes(address))
        when 4
          pointer = sqlite3_value_blob(address)
          read_bytes(pointer, sqlite3_value_bytes(address)).freeze
        end
      end

      def values(count, addresses)
        Array.new(count) { |i| value(get_int(addresses + i * 8, INT64)) }
      end

      def result(context, value)
        case value
        when nil then sqlite3_result_null(context)
        when Integer
          if INT64_RANGE.cover?(value)
            sqlite3_result_int64(context, value)
          else
            sqlite3_result_double(context, value.to_f)
          end
        when Float then sqlite3_result_double(context, value)
        when String
          if blob?(value)
            sqlite3_result_blob(context, value, value.bytesize, TRANSIENT)
          else
            sqlite3_result_text(context, value, value.bytesize, TRANSIENT)
          end
        else
          raise "can't return #{value.class}"
        end
      end
    end

    sqlite3_initialize
  end

  class Blob < String; end

  module Constants
    module Open
      READONLY = 0x1
      READWRITE = 0x2
      CREATE = 0x4
      DELETEONCLOSE = 0x8
      EXCLUSIVE = 0x10
      AUTOPROXY = 0x20
      URI = 0x40
      MEMORY = 0x80
      MAIN_DB = 0x100
      TEMP_DB = 0x200
      TRANSIENT_DB = 0x400
      MAIN_JOURNAL = 0x800
      TEMP_JOURNAL = 0x1000
      SUBJOURNAL = 0x2000
      MASTER_JOURNAL = 0x4000
      SUPER_JOURNAL = 0x4000
      NOMUTEX = 0x8000
      FULLMUTEX = 0x10000
      SHAREDCACHE = 0x20000
      PRIVATECACHE = 0x40000
      WAL = 0x80000
    end
  end

  SQLITE_VERSION = Native.sqlite3_libversion
  SQLITE_VERSION_NUMBER = Native.sqlite3_libversion_number
  SQLITE_LOADED_VERSION = Native.sqlite3_libversion
  SQLITE_PACKAGED_LIBRARIES = false
  SQLITE_PRECOMPILED_LIBRARIES = false

  class << self
    def sqlcipher? = false
    def libversion = Native.sqlite3_libversion_number
    def threadsafe = Native.sqlite3_threadsafe

    def status(parameter, reset_flag = false)
      out = Native.calloc(8)
      Native.sqlite3_status(parameter, out, out + 4, reset_flag ? 1 : 0)
      { current: Native.get_int(out, Native::INT32), highwater: Native.get_int(out + 4, Native::INT32) }
    ensure
      Native.free(out) if out
    end
  end

  class Database
    attr_reader :handle # :nodoc:
    attr_writer :statement_deadline # :nodoc:

    def close
      return self unless @handle

      # a writable connection inherited through fork is not closed: that can
      # corrupt the database
      Native.sqlite3_close_v2(@handle) if @readonly_handle || @owner == Process.pid
      @handle = nil
      self
    end

    def closed? = !@handle
    def total_changes = Native.sqlite3_total_changes(open_handle)
    def changes = Native.sqlite3_changes(open_handle)
    def last_insert_row_id = Native.sqlite3_last_insert_rowid(open_handle)
    def errmsg = Native.sqlite3_errmsg(open_handle)
    def errcode = Native.sqlite3_errcode(open_handle)
    def complete?(sql) = Native.sqlite3_complete(sql) != 0
    def transaction_active? = Native.sqlite3_get_autocommit(open_handle) == 0

    def interrupt
      Native.sqlite3_interrupt(open_handle)
      self
    end

    def trace(tracer = nil, &block)
      @tracefunc = tracer || block
      callback = proc { |_, sql| guard { @tracefunc&.call(sql) } } if @tracefunc
      Native.sqlite3_trace(open_handle, callback, 0)
      self
    end

    def busy_handler(handler = nil, &block)
      handler ||= block
      callback = proc { |_, count| guard(0) { handler.call(count) == false ? 0 : 1 } } if handler
      check Native.sqlite3_busy_handler(open_handle, callback, 0)
      self
    end

    def busy_timeout=(milliseconds)
      check Native.sqlite3_busy_timeout(open_handle, milliseconds)
    end

    def statement_timeout=(milliseconds)
      @statement_timeout = milliseconds
      @statement_deadline = nil
      callback = proc { statement_expired? ? 1 : 0 } unless milliseconds.zero?
      Native.sqlite3_progress_handler(open_handle, milliseconds.zero? ? -1 : 1000, callback, 0)
    end

    def extended_result_codes=(enable)
      check Native.sqlite3_extended_result_codes(open_handle, enable ? 1 : 0)
    end

    def authorizer=(authorizer)
      if authorizer
        callback = proc do |_, *arguments|
          guard(1) do
            case answer = authorizer.call(*arguments)
            when Integer then answer
            when true then 0
            when false then 1
            else 2
            end
          end
        end
      end
      check Native.sqlite3_set_authorizer(open_handle, callback, 0)
      @authorizer = authorizer
    end

    def collation(name, comparator)
      if comparator
        callback = proc do |_, a_bytes, a, b_bytes, b|
          guard(0) { comparator.compare(Native.text(a, a_bytes), Native.text(b, b_bytes)) }
        end
      end
      check Native.sqlite3_create_collation(open_handle, name, 1, 0, callback)
      @collations[name] = comparator
      self
    end

    def define_function(name, &block)
      define_function_with_flags(name, 1, &block)
    end

    def define_function_with_flags(name, flags, &block)
      callback = proc do |context, count, values|
        function_guard(context) { Native.result(context, block.call(*Native.values(count, values))) }
      end
      check Native.sqlite3_create_function(open_handle, name, block.arity, flags, 0, callback, nil, nil)
      @functions << block
      self
    end

    # Raises what a callback raised while SQLite was on the stack.
    def raise_callback_error # :nodoc:
      return unless @callback_error

      error = @callback_error
      @callback_error = nil
      raise error
    end

    private
      def open_v2(file, mode, zvfs)
        raise ArgumentError, "string contains null byte" if file.include?("\0")

        @owner = Process.pid
        out = Native.calloc(8)
        status = Native.sqlite3_open_v2(file, out, mode, zvfs)
        @handle = Native.get_int(out, Native::INT64)
        if status != 0
          begin
            check status
          ensure
            Native.sqlite3_close_v2(@handle)
            @handle = nil
          end
        end
        @readonly_handle = mode & Constants::Open::READONLY != 0
        self
      ensure
        Native.free(out) if out
      end

      def open16(_file)
        raise NotImplementedError, "UTF-16 databases are not supported on Fluxpinel"
      end

      def discard
        @handle = nil
        self
      end

      def disable_quirk_mode
        return false unless @handle

        [Native::DBCONFIG_DQS_DDL, Native::DBCONFIG_DQS_DML].each do |option|
          Native.sqlite3_db_config(@handle, option, 0, 0, 0, 0, 0, 0, 0, 0)
        end
        true
      end

      def exec_batch(sql, results_as_hash)
        open_handle
        rows = []
        until sql.strip.empty?
          statement = Statement.new(self, sql)
          sql = statement.remainder
          # a comment alone prepares to no statement
          next if statement.closed?

          begin
            names = nil
            while (row = statement.step_text)
              names ||= statement.columns
              rows << (results_as_hash ? names.zip(row).to_h : row)
            end
          ensure
            statement.close
          end
        end
        rows
      end

      def db_filename(name)
        Native.sqlite3_db_filename(open_handle, name)
      end

      def define_aggregator2(aggregator, name)
        arity = aggregator.respond_to?(:arity) ? aggregator.arity : -1
        instances = {}
        instance = lambda do |context|
          slot = Native.sqlite3_aggregate_context(context, 8)
          instances[slot] ||= aggregator.new
        end
        step = proc do |context, count, values|
          function_guard(context) { instance.call(context).step(*Native.values(count, values)) }
        end
        final = proc do |context|
          function_guard(context) { Native.result(context, instance.call(context).finalize) }
          instances.delete(Native.sqlite3_aggregate_context(context, 8))
        end
        check Native.sqlite3_create_function(open_handle, name, arity, 1, 0, nil, step, final)
        @functions << aggregator
        self
      end

      def open_handle
        @handle || raise(SQLite3::Exception, "cannot use a closed database")
      end

      def check(status)
        Native.check(@handle, status)
      end

      def statement_expired?
        now = Process.clock_gettime(Process::CLOCK_MONOTONIC)
        @statement_deadline ||= now + @statement_timeout / 1000.0
        now > @statement_deadline
      end

      # An exception must not unwind through SQLite's frames: it is kept until
      # the call returns.
      def guard(failure = nil)
        yield
      rescue ::Exception => error
        @callback_error ||= error
        failure
      end

      def function_guard(context)
        yield
      rescue ::Exception => error
        @callback_error ||= error
        Native.sqlite3_result_error(context, "Ruby Exception occurred", -1)
      end
  end

  class Statement
    STATUS = {
      fullscan_steps: 1, sorts: 2, autoindexes: 3, vm_steps: 4,
      reprepares: 5, runs: 6, filter_misses: 7, filter_hits: 8,
    }.freeze
    private_constant :STATUS

    def close
      Native.sqlite3_finalize(open_statement)
      @statement = nil
      self
    end

    def closed? = !@statement
    def done? = !!@done
    def column_count = Native.sqlite3_column_count(live_statement)
    def bind_parameter_count = Native.sqlite3_bind_parameter_count(live_statement)
    def sql = Native.sqlite3_sql(live_statement)
    def memused = Native.sqlite3_stmt_status(live_statement, 99, 0)

    def column_name(index)
      name = Native.sqlite3_column_name(live_statement, index)
      -name if name
    end

    def column_decltype(index) = Native.sqlite3_column_decltype(live_statement, index)
    def database_name(index) = Native.sqlite3_column_database_name(live_statement, index)

    def named_params
      statement = live_statement
      (1..Native.sqlite3_bind_parameter_count(statement)).filter_map do |index|
        name = Native.sqlite3_bind_parameter_name(statement, index)
        -name[1..] if name && !name.start_with?("?")
      end.freeze
    end

    def expanded_sql
      address = Native.sqlite3_expanded_sql(live_statement)
      Native.text(address, Native.strlen(address))
    ensure
      Native.sqlite3_free(address) if address
    end

    def reset!
      Native.sqlite3_reset(live_statement)
      @done = false
      self
    end

    def clear_bindings!
      Native.sqlite3_clear_bindings(live_statement)
      @done = false
      self
    end

    def bind_param(key, value)
      statement = live_statement
      index = case key
      when Symbol, String
        name = key.to_s
        Native.sqlite3_bind_parameter_index(statement, name.start_with?(":") ? name : ":#{name}")
      else
        Integer(key)
      end
      raise SQLite3::Exception, "no such bind parameter" if index == 0

      status = case value
      when nil then Native.sqlite3_bind_null(statement, index)
      when Integer
        if Native::INT64_RANGE.cover?(value)
          Native.sqlite3_bind_int64(statement, index, value)
        else
          Native.sqlite3_bind_double(statement, index, value.to_f)
        end
      when Float then Native.sqlite3_bind_double(statement, index, value)
      when String
        if Native.blob?(value)
          Native.sqlite3_bind_blob(statement, index, value, value.bytesize, Native::TRANSIENT)
        else
          value = value.encode(Encoding::UTF_8) unless value.encoding == Encoding::UTF_8
          Native.sqlite3_bind_text(statement, index, value, value.bytesize, Native::TRANSIENT)
        end
      else
        raise "can't prepare #{value.class}"
      end
      Native.check(@connection.handle, status)
      self
    end

    def step
      statement = advance or return
      Array.new(Native.sqlite3_column_count(statement)) do |column|
        case Native.sqlite3_column_type(statement, column)
        when 1 then Native.sqlite3_column_int64(statement, column)
        when 2 then Native.sqlite3_column_double(statement, column)
        when 3
          address = Native.sqlite3_column_text(statement, column)
          Native.text(address, Native.sqlite3_column_bytes(statement, column))
        when 4
          address = Native.sqlite3_column_blob(statement, column)
          Native.read_bytes(address, Native.sqlite3_column_bytes(statement, column)).freeze
        end
      end.freeze
    end

    # The next row with each value as SQLite's text, for Database#exec_batch.
    def step_text # :nodoc:
      statement = advance or return
      Array.new(Native.sqlite3_column_count(statement)) do |column|
        address = Native.sqlite3_column_text(statement, column)
        Native.text(address, Native.strlen(address)) unless address == 0
      end
    end

    private
      def prepare(database, sql)
        bytes = sql.bytesize
        buffer = Native.malloc(bytes + 1)
        out = Native.calloc(16)
        Native.write_bytes(buffer, sql, 0, bytes)
        Native.put_int(buffer + bytes, 2, 0)
        status = Native.sqlite3_prepare_v2(database.handle, buffer, bytes, out, out + 8)
        database.raise_callback_error
        Native.check(database.handle, status, sql)
        address = Native.get_int(out, Native::INT64)
        @statement = address unless address == 0
        database.statement_deadline = nil
        tail = Native.get_int(out + 8, Native::INT64)
        Native.read_bytes(tail, Native.strlen(tail)).force_encoding(Encoding::UTF_8)
      ensure
        Native.free(buffer) if buffer
        Native.free(out) if out
      end

      # Steps, and answers the statement when it is on a row.
      def advance
        statement = live_statement
        return if @done

        status = Native.sqlite3_step(statement)
        @connection.raise_callback_error
        case status
        when Native::ROW
          statement
        when Native::DONE
          @done = true
          nil
        else
          Native.sqlite3_reset(statement)
          Native.check(Native.sqlite3_db_handle(statement), status)
        end
      end

      def open_statement
        @statement || raise(SQLite3::Exception, "cannot use a closed statement")
      end

      def live_statement
        if @connection.closed?
          raise SQLite3::Exception, "cannot use a statement associated with a discarded database"
        end
        open_statement
      end

      def stat_for(key)
        raise TypeError, "non-symbol given" unless key.is_a?(Symbol)

        Native.sqlite3_stmt_status(live_statement, STATUS.fetch(key) { raise ArgumentError, "unknown key: #{key}" }, 0)
      end

      def stats_as_hash
        STATUS.transform_values { |code| Native.sqlite3_stmt_status(live_statement, code, 0) }
      end
  end

  class Backup
    def initialize(destination, destination_name, source, source_name)
      raise ArgumentError, "cannot backup from a closed database" if source.closed?
      raise ArgumentError, "cannot backup to a closed database" if destination.closed?

      @backup = Native.sqlite3_backup_init(destination.handle, destination_name, source.handle, source_name)
      if @backup == 0
        @backup = nil
        Native.check(destination.handle, Native.sqlite3_errcode(destination.handle))
      end
    end

    def step(pages) = Native.sqlite3_backup_step(open_backup, pages)
    def remaining = Native.sqlite3_backup_remaining(open_backup)
    def pagecount = Native.sqlite3_backup_pagecount(open_backup)

    def finish
      Native.sqlite3_backup_finish(open_backup)
      @backup = nil
    end

    private
      def open_backup
        @backup || raise(SQLite3::Exception, "cannot use a closed backup")
      end
  end
end
