// The translator initialises the full RSX register files with [unroll] loops.
// FXC spends several ms expanding those loops even when only one slot is used.
// Expand only the initialisers the shader can observe, in a temporary copy.
// Cache keys, saved sources and the arithmetic in the program stay unchanged.
#include <ctype.h>

typedef struct {
    const char *declaration, *loops, *names;
    unsigned limit;
} tp_register_file;

static const tp_register_file tp_vertex_files[] = {
    {"    float4 v[16];\n",
     "    [unroll] for (int _k=0;_k<16;_k++) v[_k]=float4(0,0,0,1);\n", "v", 16},
    {"    float4 r[32]; float4 o[16];\n",
     "    [unroll] for (int _i=0;_i<32;_i++) r[_i]=(float4)0;\n"
     "    [unroll] for (int _j=0;_j<16;_j++) o[_j]=float4(0,0,0,1);\n", "ro", 32}
};
static const tp_register_file tp_pixel_files[] = {
    {"    float4 r[48]; float4 h[48];\n",
     "    [unroll] for (int _i = 0; _i < 48; _i++) { r[_i] = (float4)0; h[_i] = (float4)0; }\n",
     "rh", 48}
};

static int tp_shader_identifier(unsigned char c) { return c == '_' || isalnum(c); }

// The generated references are always literal decimal indices. Fall back for
// dynamic addressing, unfamiliar syntax or passing the whole array anywhere.
static int tp_register_slots(const char *body, char name, unsigned limit, unsigned char *used) {
    for (const char *p = body; (p = strchr(p, name)) != NULL; ++p) {
        if ((p != body && tp_shader_identifier(p[-1])) || tp_shader_identifier(p[1])) continue;
        if (p[1] != '[' || p[2] < '0' || p[2] > '9') return 0;
        p += 2;
        unsigned slot = *p++ - '0';
        if (slot && *p >= '0' && *p <= '9') slot = 10 * slot + (*p++ - '0');
        if (*p != ']' || slot >= limit) return 0;
        used[slot] = 1;
    }
    return 1;
}

static char *tp_expand_registers(const char *source, SIZE_T length, int vertex, SIZE_T *size) {
    const char *legacy = getenv("TP_LEGACY_SHADER_INIT");
    if ((legacy && !strcmp(legacy, "1")) || !source || !length || length > 262144 ||
        memchr(source, 0, length)) return NULL;
    // At most 96 assignments. Keep a terminated input after the output so
    // lookups stay bounded even for a non-terminated D3DCompile input span.
    const size_t capacity = length + 4096;
    char *output = malloc(capacity + length + 1);
    if (!output) return NULL;
    char *input = output + capacity;
    memcpy(input, source, length);
    input[length] = 0;
    if (strstr(input, "##") || strchr(input, '\\')) goto fallback;
    const tp_register_file *file = vertex ? tp_vertex_files : tp_pixel_files;
    const char *cursor = input;
    size_t written = 0;
    for (int i = 0; i < (vertex ? 2 : 1); ++i, ++file) {
        const char *start = strstr(cursor, file->declaration);
        if (!start) goto fallback;
        start += strlen(file->declaration);
        const size_t n = strlen(file->loops);
        if (strncmp(start, file->loops, n)) goto fallback;
        memcpy(output + written, cursor, start - cursor);
        written += start - cursor;
        cursor = start + n;
        for (const char *name = file->names; *name; ++name) {
            unsigned char used[48] = {0};
            const unsigned limit = *name == 'o' ? 16 : file->limit;
            const char *value = *name == 'v' || *name == 'o' ? "float4(0,0,0,1)" : "(float4)0";
            if (!tp_register_slots(cursor, *name, limit, used)) goto fallback;
            for (unsigned j = 0; j < limit; ++j) {
                if (!used[j]) continue;
                int bytes = snprintf(output + written, capacity - written,
                                     "    %c[%u]=%s;\n", *name, j, value);
                if (bytes < 0 || (size_t)bytes >= capacity - written) goto fallback;
                written += bytes;
            }
        }
    }
    const size_t tail = length - (cursor - input);
    memcpy(output + written, cursor, tail + 1);
    *size = written + tail;
    return output;
fallback:
    free(output);
    return NULL;
}

static HRESULT tp_compile_raw(LPCVOID source, SIZE_T length, LPCSTR name, const D3D_SHADER_MACRO *defs,
 ID3DInclude *includes, LPCSTR mainfn, LPCSTR model, UINT a, UINT b, ID3DBlob **code, ID3DBlob **err) {
    if (name && model && mainfn && code && !defs && !includes && !a && !b && !strcmp(mainfn, "main") &&
        ((!strcmp(name,"xvs") && !strcmp(model,"vs_5_0")) ||
         (!strcmp(name,"xps") && !strcmp(model,"ps_5_0")))) {
        SIZE_T n;
        char *expanded = tp_expand_registers(source, length, name[1] == 'v', &n);
        if (expanded) {
            ID3DBlob *result = NULL;
            HRESULT hr = D3DCompile(expanded, n, name, NULL, NULL, mainfn, model, 0, 0, &result, NULL);
            free(expanded);
            if (SUCCEEDED(hr) && result) {
                *code = result;
                if (err) *err = NULL;
                return hr;
            }
            if (result) result->lpVtbl->Release(result);
        }
    }
    // Report diagnostics against the unmodified source and its line numbers.
    return D3DCompile(source, length, name, defs, includes, mainfn, model, a, b, code, err);
}
