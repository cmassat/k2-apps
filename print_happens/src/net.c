// From ../../paint/net.c.
#include "ui.h"
#include "net.h"
#include "print.h"

#ifndef PRINTER
#define PRINTER	""                      // or "address:port"; the PRINTER button changes it
#endif
#define SETTINGS	"PRINTHAP.CFG"      // on the SD card: only the printer's address

static char	printer[40] = PRINTER;
static char	ssid[33], password[65];
static bool	module_ready;

static const char * wifi_reason(void)
{
	static const char * const	reasons[] = {
		"", "THE NETWORK DID NOT ANSWER", "WRONG PASSWORD", "NO SUCH NETWORK",
		"JOINING FAILED", "NO REPLY FROM THE MODULE", "REFUSED, OR NOTHING THERE",
		"NAME EMPTY OR TOO LONG"
	};
	char	e = wifi_error();
	return reasons[e < 8 ? e : 0];
}

static bool find_module(const char * title)
{
	if (module_ready)
		return true;
	ui_dialog(title);
	ui_line(9, "LOOKING FOR THE WI-FI MODULE...");
	module_ready = init_wifi();
	if (!module_ready)
		ui_message(title, "NO WI-FI MODULE FOUND", wifi_reason());
	return module_ready;
}

void net_init(void)
{
	if (open_file(SETTINGS))
	{
		char		text[40];
		unsigned	n = read_file(text, sizeof(text) - 1);
		char		k = 0;
		while (k < n && text[k] > ' ' && text[k] < 127)
			k++;
		text[k] = 0;
		if (k)
			strcpy(printer, text);
		close_file();
	}
}

static bool save_settings(void)
{
	if (!create_file(SETTINGS))
		return false;
	write_file(printer, strlen(printer));
	return finish_file();
}

static void join(void)
{
	if (!ui_ask("JOIN A NETWORK", "ITS NAME:", ssid, sizeof(ssid), false) || !ssid[0])
		return;
	password[0] = 0;
	if (ui_ask("JOIN A NETWORK", "PASSWORD, OR NOTHING IF NONE:", password, sizeof(password), true))
	{
		ui_dialog("JOIN A NETWORK");
		ui_line(9, "JOINING. IT CAN TAKE 40 SECONDS");
		if (!wifi_join(ssid, password, true))
			ui_message("JOIN A NETWORK", "NOT JOINED", wifi_reason());
	}
	memset(password, 0, sizeof(password));
}

void net_wifi(void)
{
	static const char * const	buttons[] = {"JOIN A NETWORK", "RESET", "CLOSE"};
	static char	name[33], ip[16];

	if (!find_module("WI-FI"))
		return;
	for (;;)
	{
		ui_dialog("WI-FI");
		ui_line(8, "ASKING THE MODULE...");
		bool	on = wifi_network(name);
		wifi_address(ip, on ? 10 : 0);
		ui_line(8, "NETWORK:");
		ui_line(9, on ? name : "NONE");
		ui_line(12, "THE K2'S ADDRESS:");
		ui_line(13, *ip ? ip : "NONE");
		char	choice = ui_choose(17, buttons, 3);
		if (choice == 2)
			return;
		if (choice == 0)
			join();
		else
		{
			ui_dialog("WI-FI");
			ui_line(9, "RESETTING THE MODULE...");
			if (!wifi_reset())
				ui_message("WI-FI", "RESET FAILED", wifi_reason());
		}
	}
}

static bool on_network(const char * title)
{
	static char	ip[16];
	if (!find_module(title))
		return false;
	ui_dialog(title);
	ui_line(9, "WAITING FOR THE NETWORK...");
	if (wifi_address(ip, 10))
		return true;
	ui_message(title, "NOT ON A NETWORK", "JOIN ONE: MAIN MENU, WI-FI");
	return false;
}

static void use_printer(const char * address)
{
	if (!strcmp(address, printer))
		return;
	strcpy(printer, address);
	if (!save_settings())
		ui_message("PRINTER", "NOT SAVED ON THE SD CARD:", "IT IS KEPT UNTIL YOU QUIT");
}

static bool find_printer(void)
{
	static K2Printer	found[8];
	static const char *	names[8];
	static char			detail[40];

	if (!on_network("FIND PRINTERS"))
		return false;
	ui_dialog("FIND PRINTERS");
	ui_line(9, "LOOKING FOR PRINTERS...");
	char	n = ipp_find(found, 8);
	if (!n)
	{
		if (ipp_error())
			ui_message("FIND PRINTERS", "THE SEARCH FAILED", wifi_reason());
		else
			ui_message("FIND PRINTERS", "NONE FOUND. IS IT SWITCHED ON?", "YOU CAN TYPE ITS ADDRESS TOO");
		return false;
	}
	for (char i = 0; i < n; i++)
		names[i] = found[i].name;
	char	choice = ui_pick("FIND PRINTERS", names, n);
	if (choice == n)
		return false;
	use_printer(found[choice].address);
	sprintf(detail, "%s, %s", found[choice].address, found[choice].color ? "COLOUR" : "GREY");
	ui_message("PRINTER", found[choice].name, detail);
	return true;
}

bool net_printer(void)
{
	static const char * const	buttons[] = {"FIND", "TYPE ADDRESS", "CLOSE"};
	static char	text[40];
	for (;;)
	{
		ui_dialog("PRINTER");
		ui_line(9, "THE PRINTER'S ADDRESS:");
		ui_line(10, printer[0] ? printer : "NONE YET");
		char	choice = ui_choose(17, buttons, 3);
		if (choice == 2)
			return false;
		if (choice == 0)
		{
			if (find_printer())
				return true;
			continue;
		}
		strcpy(text, printer);
		if (ui_ask("PRINTER", "IP ADDRESS, LIKE 192.168.1.100", text, sizeof(text), false) && text[0])
		{
			use_printer(text);
			return true;
		}
	}
}

const char * net_printer_name(void)
{
	return printer[0] ? printer : "NONE YET";
}

void net_print(const Design * d)
{
	static const char * const	errors[] = {
		"", "NO CONNECTION TO THE PRINTER", "THE PRINTER DID NOT ANSWER", "THAT IS NOT AN IPP PRINTER",
		"IT DOES NOT TAKE PWG RASTER", "THE PRINTER REFUSED THE JOB"
	};
	static char	detail[40];

	if ((!printer[0] && !net_printer()) || !on_network("PRINT"))
		return;
	ui_dialog("PRINT");
	ui_line(8, "ASKING THE PRINTER...");
	ui_line(9, printer);
	PrintResult	result = print_design(d, printer);
	if (result == PRINT_DONE)
	{
		ui_message("PRINT", "IT HAPPENED! THE PRINTER HAS IT.",
			d->type == CARD ? "FOLD IT IN HALF, TWICE" : d->type == BANNER ? "TRIM THE PAGES, TAPE THEM" : "");
		return;
	}
	if (result == PRINT_STOPPED)
	{
		ui_message("PRINT", "STOPPED", "THE PRINTER MAY PRINT A PART");
		return;
	}
	if (print_error() == K2_IPP_WIFI)
		strcpy(detail, wifi_reason());
	else if (print_status() == 0x0507)
		strcpy(detail, "IT IS BUSY: TRY AGAIN LATER");
	else
		sprintf(detail, "STATUS $%x", print_status());
	ui_message("PRINT", errors[print_error()], detail);
}
