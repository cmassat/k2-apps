// The parts of Print Happens that make pages, on a PC:  host LIBRARY SCRIPT OUT.ppm [COSTS]
// Script: as in ../src/ready.c, or "ready TYPE N". Then "panel" and dots per unit * 256, or
// "page", its number, and the paper's width and height (2550 3300).
#include "../src/page.h"
#include "../src/ready.h"
#undef printf
#undef puts

static FILE *			file;
static unsigned long	size;
static FILE *			out;
static FILE *			cost;           // with a fourth argument: rows, how many alike, runs in each
static unsigned			width;
static unsigned long	rows, distinct, runs;
static const uchar		inks[8][3] = {{255, 255, 255}, {255, 230, 0}, {0, 70, 220}, {0, 165, 40},
	{225, 25, 25}, {255, 130, 0}, {140, 20, 185}, {0, 0, 0}};
static const char *		library;

bool init_sd(void) { return true; }
bool open_file(const char * name)
{
	(void)name;
	if (file)
		fclose(file);
	file = fopen(library, "rb");
	fseek(file, 0, SEEK_END);
	size = ftell(file);
	rewind(file);
	return true;
}
unsigned read_file(void * to, unsigned n) { return fread(to, 1, n, file); }
unsigned long read_file_far(far_t to, unsigned long n) { return fread((void *)to, 1, n, file); }
void close_file(void) {}
unsigned long file_size(void) { return size; }
char file_error(void) { return 0; }
bool change_dir(const char * path) { (void)path; return true; }
void far_copy(far_t to, far_t from, unsigned long n) { memcpy((void *)to, (void *)from, n); }
void far_fill(far_t to, char v, unsigned long n) { memset((void *)to, v, n); }
far_t gfx_alloc(unsigned long n) { return (far_t)malloc(n); }

// As much memory as on the K2, and it is checked
static unsigned long	used, most;
static struct { far_t at; unsigned long n; } live[32];
far_t sram_alloc(unsigned long n)
{
	if (used + n > 420000ul)
		return 0;
	for (int i = 0; i < 31; i++)
		if (!live[i].at)
		{
			used += n;
			if (used > most)
				most = used;
			live[i].n = n;
			return live[i].at = (far_t)malloc(n);
		}
	return 0;
}
void sram_free(far_t at)
{
	for (int i = 0; i < 32; i++)
		if (at && live[i].at == at)
		{
			used -= live[i].n;
			live[i].at = 0;
			free((void *)at);
		}
}

static bool sink(const uchar * row, unsigned same)
{
	unsigned long	before = runs;
	static uchar	rgb[MAX_WIDTH * 3];
	for (unsigned i = 0; i < width; i++)
	{
		if (row[i] > 7)
		{
			fprintf(stderr, "colour %d\n", row[i]);
			exit(1);
		}
		memcpy(rgb + 3 * i, inks[row[i]], 3);
		runs += !i || row[i] != row[i - 1];
	}
	if (cost)
		fprintf(cost, "%lu %u %lu\n", rows, same, runs - before);
	distinct++;
	rows += same;
	while (same--)
		fwrite(rgb, 3, width, out);
	return true;
}

int main(int argc, char ** argv)
{
	static Design	d;
	char			text[200];
	char			p = 0;
	if (argc > 4)
		cost = fopen(argv[4], "w");
	library = argv[1];
	if (lib_open(0) != LIB_OK)
		return 1;
	FILE *	script = fopen(argv[2], "r");
	while (fgets(text, sizeof(text), script))
	{
		text[strcspn(text, "\n")] = 0;
		char *	arg = strchr(text, ' ');
		arg = arg ? arg + 1 : text;
		#define IS(word) (!strncmp(text, word, strlen(word)))
		if (IS("ready"))
			ready_make(atoi(arg), atoi(arg + 2), &d);
		else if (IS("panel") || IS("page"))
		{
			char	head[32];
			int		w, h;
			out = tmpfile();
			if (IS("page"))
			{
				unsigned	n = 0, high = 3300;
				width = 2550;
				sscanf(arg, "%u %u %u", &n, &width, &high);
				fprintf(stderr, "%u pages, ", page_count(&d, width, high));
				page_render(&d, n, width, high, sink);
				if (rows != high)
					fprintf(stderr, "ROWS %lu ", rows);
			}
			else
			{
				static View	v;
				design_measure(&d, p, &w, &h);
				v.w = w, v.h = h, v.scale = atoi(arg);
				width = (long)w * v.scale >> 8;
				render_begin(&v);
				if (!design_draw(&d, p))
					fprintf(stderr, "INCOMPLETE ");
				render_rows(0, (long)h * v.scale >> 8, width, sink);
			}
			FILE *	ppm = fopen(argv[3], "wb");
			fprintf(ppm, "P6 %u %lu 255\n", width, rows);
			rewind(out);
			for (size_t n; (n = fread(head, 1, sizeof(head), out)) > 0;)
				fwrite(head, 1, n, ppm);
			fclose(ppm);
			fprintf(stderr, "%s: %u x %lu, %lu different rows, %lu runs, %lu bytes of memory\n",
				argv[3], width, rows, distinct, runs, most);
			return 0;
		}
		else if (!ready_line(&d, text, &p))
			fprintf(stderr, "what is %s?\n", text);
	}
	return 1;
}
