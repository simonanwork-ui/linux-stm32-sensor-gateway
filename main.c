#include <stdio.h>
#include <string.h>
typedef struct{
        float temp;
        float hum;
}SensorData;


int parse_sensor(const char *line, SensorData *out){
	int end=-1;
        int count = sscanf(line,"DATA:{\"temp\":%f,\"hum\":%f}%n",&out->temp,&out->hum,&end);
        if(count==2 && end>=0 && (line[end]=='\0'||(line[end]=='\n'&&line[end+1]=='\0'))){
	return 1;}
	else{
	return 0;}
}

int main(void)
{
    char line[256];
        SensorData out;
	int valid_count = 0;
	int error_count = 0;
FILE *csv = fopen("data.csv","w");
if(csv == NULL){
	printf("Cannot open data.csv\n");
	return 1;
}
if (fprintf(csv, "temp,hum\n") < 0)
{
    printf("Cannot write CSV header\n");
    fclose(csv);
    return 1;
}
while(fgets(line,sizeof(line),stdin) !=NULL){
	if (strchr(line, '\n') == NULL)
	{
	    int next = getchar();

	if (next != '\n' && next != EOF)
    	{
        	printf("Input line too long\n");
		while(next !='\n' && next != EOF){
		next = getchar();
		}
		error_count++;
		continue;
	    }
	}
if (parse_sensor(line, &out) == 1)
{
    printf("temp: %.1f, hum: %.1f\n", out.temp, out.hum);

    if (fprintf(csv, "%.1f,%.1f\n", out.temp, out.hum) < 0)
    {
        printf("Cannot write CSV data\n");
        fclose(csv);
        return 1;
    }

    valid_count++;
}
        	else{
        	printf("Data is error\n");
		error_count++;
	}
}
if (ferror(stdin))
{
    printf("Cannot read input\n");
    fclose(csv);
    return 1;
}
if (fclose(csv) != 0)
{
    printf("Cannot close CSV file\n");
    return 1;
}
printf("Valid: %d, Errors: %d\n", valid_count, error_count);
return 0;
}
